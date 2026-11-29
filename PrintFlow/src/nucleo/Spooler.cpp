#include "nucleo/Spooler.hpp"

#include <algorithm>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"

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
    if (encerrando) {
        monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                          "'" + nomeArquivo + "' recusado: o sistema está sendo encerrado");
        return std::nullopt;
    }

    // ===== PASSO 1 — DOWN(vagas): reservar um lugar no spool =================
    if (!vagas.try_acquire()) {
        // Spool cheio => BACKPRESSURE: o produtor é freado em vez de
        // empurrar trabalho infinitamente para dentro do sistema.
        monitor.registrar(TipoEvento::FILA_CHEIA, nomeProcesso,
                          "spool cheio (" + std::to_string(config.capacidadeDoSpool) +
                              " trabalhos): '" + nomeArquivo + "' aguardando vaga");
        bool conseguiuVaga = false;
        if (config.esperaMaximaPorVaga > 0) {
            // O contador permite que o encerramento saiba quantos produtores
            // estão presos aqui e acorde todos (ver Spooler::encerrar).
            produtoresAguardandoVaga++;
            if (!encerrando) {
                conseguiuVaga = vagas.try_acquire_for(relogio.paraDuracaoReal(config.esperaMaximaPorVaga));
            }
            produtoresAguardandoVaga--;
        }
        if (!conseguiuVaga) {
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
    if (encerrando) {
        // Fomos acordados pelo encerramento: devolve a vaga e desiste.
        vagas.release();
        monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                          "'" + nomeArquivo + "' recusado: o sistema está sendo encerrado");
        return std::nullopt;
    }

    // ===== PASSO 2 — REGIÃO CRÍTICA: inserir no fim da fila ===================
    TrabalhoImpressao novo;
    size_t posicao = 0;
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        novo.id = proximoId++;
        novo.idProcesso = idProcesso;
        novo.nomeProcesso = nomeProcesso;
        novo.nomeArquivo = nomeArquivo;
        novo.totalPaginas = paginas;
        novo.paginasRestantes = paginas;
        novo.estado = EstadoTrabalho::PRONTO;
        novo.chegada = relogio.agora();
        novo.entrouNaFilaEm = novo.chegada;

        fila.push_back(novo);  // FIFO: entra no FIM da fila
        ocupacao++;
        posicao = fila.size();
        picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
        picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
    }  // <- mutex liberado aqui

    monitor.registrar(TipoEvento::TRABALHO_RECEBIDO, nomeDoTrabalho(novo.id),
                      "'" + nomeArquivo + "' (" + std::to_string(paginas) + " pág) de " +
                          nomeProcesso + " entrou na fila (posição " + std::to_string(posicao) + ")");

    // ===== PASSO 3 — UP(trabalhosProntos): avisa o escalonador ================
    trabalhosProntos.release();
    return novo.id;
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
    // Voltar ao spool ocupa uma vaga, como qualquer trabalho que entra.
    // Não esperamos: a interface não pode ficar travada.
    if (!vagas.try_acquire()) {
        erro = "spool cheio; tente de novo quando abrir vaga";
        return false;
    }
    bool encontrado = false;
    int paginasRestantes = 0;
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        auto item = std::find_if(dlq.begin(), dlq.end(),
                                 [&](const TrabalhoImpressao& t) { return t.id == idTrabalho; });
        if (item != dlq.end()) {
            TrabalhoImpressao trabalho = std::move(*item);
            dlq.erase(item);
            trabalho.falhas = 0;  // nova chance completa
            trabalho.estado = EstadoTrabalho::PRONTO;
            trabalho.motivoDaFalha.clear();
            trabalho.entrouNaFilaEm = relogio.agora();
            paginasRestantes = trabalho.paginasRestantes;
            inserirNaOrdemDeChegada(std::move(trabalho));
            ocupacao++;
            picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
            picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
            encontrado = true;
        }
    }
    if (!encontrado) {
        vagas.release();  // devolve a vaga que reservamos
        erro = "o trabalho " + nomeDoTrabalho(idTrabalho) + " não está na DLQ";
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
    if (encerrando.exchange(true)) return;  // já estava encerrando

    // Acorda quem pode estar dormindo em um semáforo, para nenhuma thread
    // ficar presa para sempre. Depois do encerramento os contadores dos
    // semáforos deixam de ter significado: só importa acordar todo mundo.
    trabalhosProntos.release();  // o escalonador (se estiver no DOWN)
    int presos = produtoresAguardandoVaga.load();
    if (presos > 0) vagas.release(presos);  // processos esperando vaga

    // Trava e solta o mutex antes de notificar: garante que quem estava
    // verificando a condição já está dormindo e vai receber o aviso.
    { std::lock_guard<std::mutex> trava(mutexFila); }
    cvConclusao.notify_all();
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
