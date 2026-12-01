#include "nucleo/Spooler.hpp"

#include <algorithm>
#include <chrono>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"

namespace {

// Tempo REAL entre as tentativas de um produtor contado no corte (esperarVaga).
constexpr std::chrono::milliseconds INTERVALO_DE_RECHECAGEM{50};

// Vaga reservada que ainda não pertence a um trabalho (RAII). Se quem reservou
// desistir, ou se uma exceção acontecer no meio do caminho, a vaga é devolvida.
class VagaReservada {
public:
    explicit VagaReservada(std::counting_semaphore<>& semaforo) : vagas(&semaforo) {}
    ~VagaReservada() { devolver(); }
    VagaReservada(const VagaReservada&) = delete;
    VagaReservada& operator=(const VagaReservada&) = delete;

    void devolver() {  // UP(vagas)
        if (vagas != nullptr) vagas->release();
        vagas = nullptr;
    }
    void entregarAoTrabalho() { vagas = nullptr; }  // agora a vaga é do trabalho

private:
    std::counting_semaphore<>* vagas;
};

}  // namespace

Spooler::Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor)
    : config(config),
      relogio(relogio),
      monitor(monitor),
      vagas(config.capacidadeDoSpool > 0 ? config.capacidadeDoSpool : 1),  // começa com N vagas
      trabalhosProntos(0) {}                                                // começa sem trabalhos

// -----------------------------------------------------------------------------
// PRODUTOR: chamado pela thread de um Processo.
// -----------------------------------------------------------------------------
std::optional<int> Spooler::enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                           const std::string& nomeArquivo, int paginas) {
    if (paginas <= 0) return std::nullopt;
    const auto recusarPorEncerramento = [&]() -> std::optional<int> {
        monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                          "'" + nomeArquivo + "' recusado: o sistema está sendo encerrado");
        return std::nullopt;
    };
    if (encerrando) return recusarPorEncerramento();
    passarPeloPonto(PontoDeTeste::ANTES_DE_RESERVAR);

    // ===== PASSO 1 — DOWN(vagas): reservar um lugar no spool =================
    if (!vagas.try_acquire()) {
        // Spool cheio => BACKPRESSURE: o produtor é freado em vez de
        // empurrar trabalho infinitamente para dentro do sistema.
        monitor.registrar(TipoEvento::FILA_CHEIA, nomeProcesso,
                          "spool cheio (" + std::to_string(config.capacidadeDoSpool) +
                              " trabalhos): '" + nomeArquivo + "' aguardando vaga");
        const EsperaPorVaga espera =
            config.esperaMaximaPorVaga > 0 ? esperarVaga() : EsperaPorVaga::TEMPO_ESGOTADO;
        if (espera == EsperaPorVaga::ENCERRANDO) return recusarPorEncerramento();
        if (espera == EsperaPorVaga::TEMPO_ESGOTADO) {
            // Rejeição CONTROLADA: registrada em log/métrica e informada ao
            // processo pelo retorno. Nenhum trabalho some em silêncio.
            std::string detalhe = config.esperaMaximaPorVaga > 0
                                      ? "nenhuma vaga abriu em " + segundos(config.esperaMaximaPorVaga)
                                      : "spool cheio (política: rejeitar na hora)";
            monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                              "'" + nomeArquivo + "' rejeitado: " + detalhe);
            return std::nullopt;
        }
    }
    VagaReservada vaga(vagas);
    passarPeloPonto(PontoDeTeste::VAGA_RESERVADA);

    // ===== PASSO 2 — REGIÃO CRÍTICA: inserir no fim da fila ===================
    // A checagem de 'encerrando' e a inserção ficam na MESMA região crítica que
    // o corte do encerramento usa: ou o trabalho entra antes do corte, ou não entra.
    TrabalhoImpressao novo;
    size_t posicao = 0;
    bool aceito = false;
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        if (!encerrando) {
            novo.id = proximoId;
            novo.idProcesso = idProcesso;
            novo.nomeProcesso = nomeProcesso;
            novo.nomeArquivo = nomeArquivo;
            novo.totalPaginas = paginas;
            novo.paginasRestantes = paginas;
            novo.estado = EstadoTrabalho::PRONTO;
            novo.chegada = relogio.agora();
            novo.entrouNaFilaEm = novo.chegada;

            fila.push_back(novo);  // FIFO: entra no FIM da fila
            vaga.entregarAoTrabalho();
            proximoId++;
            ocupacao++;
            posicao = fila.size();
            picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
            picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
            aceito = true;
        }
    }  // <- mutex liberado aqui
    if (!aceito) {
        // Devolve a vaga ANTES de registrar o evento: um produtor contado no
        // corte pode estar esperando justamente por ela.
        vaga.devolver();
        return recusarPorEncerramento();
    }

    monitor.registrar(TipoEvento::TRABALHO_RECEBIDO, nomeDoTrabalho(novo.id),
                      "'" + nomeArquivo + "' (" + std::to_string(paginas) + " pág) de " +
                          nomeProcesso + " entrou na fila (posição " + std::to_string(posicao) + ")");

    // ===== PASSO 3 — UP(trabalhosProntos): avisa o escalonador ================
    trabalhosProntos.release();
    return novo.id;
}

Spooler::EsperaPorVaga Spooler::esperarVaga() {
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        if (encerrando) return EsperaPorVaga::ENCERRANDO;  // depois do corte ninguém mais espera
        produtoresAguardandoVaga++;                        // se houver corte, haverá um sinal para nós
    }
    passarPeloPonto(PontoDeTeste::REGISTRADO);
    bool obteve = vagas.try_acquire_for(relogio.paraDuracaoReal(config.esperaMaximaPorVaga));
    passarPeloPonto(PontoDeTeste::ESPERA_TERMINOU);
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        if (!encerrando) {  // caso normal: saímos do registro antes de qualquer corte
            produtoresAguardandoVaga--;
            return obteve ? EsperaPorVaga::CONSEGUIU : EsperaPorVaga::TEMPO_ESGOTADO;
        }
    }

    // Fomos contados no corte, então encerrar() fez um UP por nossa causa.
    // Pegamos exatamente UMA permissão e não a devolvemos: é isso que impede
    // que sobrem permissões. Se a nossa espera acabou sem vaga, o sinal pode
    // estar por um instante com outra chamada, que não consegue mais inserir e
    // vai devolvê-lo. Tentar de novo em intervalos curtos (em vez de um
    // acquire() sem limite) também evita depender de um único aviso.
    while (!obteve) obteve = vagas.try_acquire_for(INTERVALO_DE_RECHECAGEM);
    passarPeloPonto(PontoDeTeste::PERMISSAO_OBTIDA);
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        produtoresAguardandoVaga--;
        permissoesBaixadas++;
    }
    return EsperaPorVaga::ENCERRANDO;
}

// -----------------------------------------------------------------------------
// CONSUMIDOR: chamado pela thread do Escalonador.
// -----------------------------------------------------------------------------
bool Spooler::aguardarTrabalhoPronto() {
    // DOWN(trabalhosProntos): se for 0, a thread DORME aqui (sem gastar CPU)
    // até alguém fazer UP (novo trabalho, trabalho devolvido ou encerramento).
    trabalhosProntos.acquire();
    return !encerrando;
}

std::optional<TrabalhoImpressao> Spooler::retirarProximoTrabalho(PoliticaEscalonamento politica,
                                                                 const std::string& nomeImpressora) {
    std::lock_guard<std::mutex> trava(mutexFila);  // ---- REGIÃO CRÍTICA ----
    if (fila.empty()) return std::nullopt;         // não deveria acontecer (semáforo garante)

    // A REGRA (qual trabalho sai) pertence ao Escalonador; o Spooler só
    // executa a retirada dentro da sua região crítica.
    size_t indice = Escalonador::escolherTrabalho(fila, politica);
    TrabalhoImpressao trabalho = std::move(fila[indice]);
    fila.erase(fila.begin() + static_cast<std::ptrdiff_t>(indice));

    // Transição PRONTO -> IMPRIMINDO ("despacho").
    double agora = relogio.agora();
    trabalho.esperaAcumulada += agora - trabalho.entrouNaFilaEm;  // fecha o período em PRONTO
    if (trabalho.inicio < 0) trabalho.inicio = agora;              // primeira vez que imprime
    trabalho.estado = EstadoTrabalho::IMPRIMINDO;
    trabalho.impressora = nomeImpressora;
    return trabalho;
}

// -----------------------------------------------------------------------------
// Chamados pela thread de uma Impressora.
// -----------------------------------------------------------------------------
void Spooler::concluirTrabalho(TrabalhoImpressao trabalho) {
    trabalho.estado = EstadoTrabalho::CONCLUIDO;  // IMPRIMINDO -> CONCLUIDO
    trabalho.fim = relogio.agora();
    std::string mensagem = "'" + trabalho.nomeArquivo + "' concluído na " + trabalho.impressora +
                           " | espera " + segundos(trabalho.tempoDeEspera()) +
                           " | retorno " + segundos(trabalho.tempoDeRetorno());
    int id = trabalho.id;
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        concluidos.push_back(std::move(trabalho));
        ocupacao--;
    }
    monitor.registrar(TipoEvento::TRABALHO_CONCLUIDO, nomeDoTrabalho(id), mensagem);
    cvConclusao.notify_all();
    vagas.release();  // UP(vagas): o trabalho saiu do spool; um produtor pode entrar
}

void Spooler::devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo) {
    trabalho.interrupcoes++;
    if (contaComoFalha(motivo)) trabalho.falhas++;
    const std::string nome = nomeDoTrabalho(trabalho.id);

    bool vaiParaDLQ = contaComoFalha(motivo) && config.limiteDeFalhas > 0 &&
                      trabalho.falhas >= config.limiteDeFalhas;

    if (vaiParaDLQ) {
        // ----- Dead Letter Queue: falhou vezes demais ------------------------
        trabalho.estado = EstadoTrabalho::FALHOU;
        trabalho.entrouNaDLQEm = relogio.agora();
        trabalho.motivoDaFalha = "atingiu o limite de " + std::to_string(config.limiteDeFalhas) +
                                 " falhas; última: " + nomeDoMotivo(motivo) + " na " + trabalho.impressora;
        std::string mensagem = trabalho.motivoDaFalha + " | páginas preservadas: " +
                               std::to_string(trabalho.paginasImpressas()) + "/" +
                               std::to_string(trabalho.totalPaginas);
        {
            std::lock_guard<std::mutex> trava(mutexFila);
            dlq.push_back(std::move(trabalho));
            ocupacao--;
        }
        monitor.registrar(TipoEvento::TRABALHO_NA_DLQ, nome, mensagem);
        cvConclusao.notify_all();
        vagas.release();  // UP(vagas): saiu do spool ativo
        return;
    }

    // ----- Volta para a fila (IMPRIMINDO -> PRONTO) ----------------------------
    trabalho.estado = EstadoTrabalho::PRONTO;
    trabalho.entrouNaFilaEm = relogio.agora();  // começa um novo período de espera
    std::string mensagem = "voltou para a fila com " + std::to_string(trabalho.paginasRestantes) +
                           " de " + std::to_string(trabalho.totalPaginas) +
                           " páginas restantes (motivo: " + nomeDoMotivo(motivo) + ")";
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        inserirNaOrdemDeChegada(std::move(trabalho));
        picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
    }
    monitor.registrar(TipoEvento::TRABALHO_DEVOLVIDO, nome, mensagem);
    // Não faz DOWN em 'vagas': o trabalho nunca devolveu a vaga dele.
    trabalhosProntos.release();  // UP: existe trabalho pronto de novo
}

void Spooler::inserirNaOrdemDeChegada(TrabalhoImpressao trabalho) {
    // O trabalho devolvido é mais antigo que os que estão esperando, então
    // normalmente ele volta para a FRENTE da fila ("mais antigo na frente").
    auto posicao = std::find_if(fila.begin(), fila.end(), [&](const TrabalhoImpressao& outro) {
        return outro.id > trabalho.id;
    });
    fila.insert(posicao, std::move(trabalho));
}

// -----------------------------------------------------------------------------
// DLQ: reenvio manual (comando da interface).
// -----------------------------------------------------------------------------
bool Spooler::reenviarDaDLQ(int idTrabalho, std::string& erro) {
    if (encerrando) {
        erro = "o sistema está sendo encerrado";
        return false;
    }
    passarPeloPonto(PontoDeTeste::ANTES_DE_RESERVAR);
    // Voltar ao spool ocupa uma vaga, como qualquer trabalho que entra.
    // Não esperamos: a interface não pode ficar travada.
    if (!vagas.try_acquire()) {
        erro = "spool cheio; tente de novo quando abrir vaga";
        return false;
    }
    VagaReservada vaga(vagas);
    passarPeloPonto(PontoDeTeste::VAGA_RESERVADA);

    bool encerrou = false;
    bool encontrado = false;
    int paginasRestantes = 0;
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        encerrou = encerrando;  // mesma região crítica do corte (ver enviarTrabalho)
        auto item = encerrou ? dlq.end()
                             : std::find_if(dlq.begin(), dlq.end(),
                                            [&](const TrabalhoImpressao& t) { return t.id == idTrabalho; });
        if (item != dlq.end()) {
            // Insere uma CÓPIA e só depois apaga o original: se faltar memória
            // na inserção, o trabalho continua na DLQ em vez de se perder.
            TrabalhoImpressao trabalho = *item;
            trabalho.falhas = 0;  // nova chance completa
            trabalho.estado = EstadoTrabalho::PRONTO;
            trabalho.motivoDaFalha.clear();
            trabalho.entrouNaFilaEm = relogio.agora();
            paginasRestantes = trabalho.paginasRestantes;
            inserirNaOrdemDeChegada(std::move(trabalho));
            dlq.erase(item);
            vaga.entregarAoTrabalho();
            ocupacao++;
            picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
            picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
            encontrado = true;
        }
    }
    if (!encontrado) {
        vaga.devolver();  // não vamos usar a vaga que reservamos
        erro = encerrou ? std::string("o sistema está sendo encerrado")
                        : "o trabalho " + nomeDoTrabalho(idTrabalho) + " não está na DLQ";
        return false;
    }
    monitor.registrar(TipoEvento::TRABALHO_REENVIADO, nomeDoTrabalho(idTrabalho),
                      "reenviado manualmente da DLQ para a fila (" + std::to_string(paginasRestantes) +
                          " páginas restantes)");
    trabalhosProntos.release();  // UP: há trabalho pronto
    return true;
}

// -----------------------------------------------------------------------------
// Utilidades
// -----------------------------------------------------------------------------
bool Spooler::aguardarConcluidos(size_t quantidade, double limiteSimulado) {
    std::unique_lock<std::mutex> trava(mutexFila);
    cvConclusao.wait_for(trava, relogio.paraDuracaoReal(limiteSimulado),
                         [&] { return concluidos.size() >= quantidade || encerrando; });
    return concluidos.size() >= quantidade;
}

void Spooler::encerrar() {
    {
        // O CORTE. Registro dos produtores, inserções e este bloco usam a mesma
        // trava: cada produtor ou foi contado aqui (e vai consumir o seu sinal)
        // ou nem chega a esperar. Por isso a conta de permissões sempre fecha.
        std::lock_guard<std::mutex> trava(mutexFila);
        if (encerrando) return;  // já estava encerrando
        encerrando = true;
        sinaisEmitidos = produtoresAguardandoVaga;
        if (sinaisEmitidos > 0) vagas.release(sinaisEmitidos);  // um UP por produtor registrado
    }
    trabalhosProntos.release();  // acorda o escalonador (se estiver no DOWN)
    cvConclusao.notify_all();    // acorda quem está em aguardarConcluidos()
}

FotoSpooler Spooler::foto() const {
    std::lock_guard<std::mutex> trava(mutexFila);
    FotoSpooler foto;
    foto.fila.assign(fila.begin(), fila.end());
    foto.concluidos = concluidos;
    foto.dlq = dlq;
    foto.capacidade = config.capacidadeDoSpool;
    foto.ocupacao = ocupacao;
    foto.picoDaFila = picoDaFila;
    foto.picoDeOcupacao = picoDeOcupacao;
    return foto;
}
