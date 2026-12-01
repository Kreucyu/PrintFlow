#include "nucleo/PrintFlow.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"

namespace {

// Última proteção do núcleo: nenhum componente chega a ser criado com uma
// configuração inválida, seja qual for a interface usada.
const Configuracao& exigirValida(const Configuracao& configuracao) {
    const std::string erro = validarConfiguracao(configuracao);
    if (!erro.empty()) throw std::invalid_argument("configuração inválida: " + erro);
    return configuracao;
}

void informar(std::string* destino, const std::string& mensagem) {
    if (destino != nullptr) *destino = mensagem;
}

std::string erroDoLog(const std::string& caminho) {
    return "não foi possível abrir o arquivo de log '" + caminho + "' (a pasta existe e permite gravação?)";
}

}  // namespace

PrintFlow::PrintFlow(const Configuracao& configuracao)
    : config(exigirValida(configuracao)),
      relogioSimulado(config.msReaisPorSegundoSimulado),
      monitor(relogioSimulado, config.maximoDeEventosGuardados, config.monitoramentoAtivo),
      spoolerCentral(config, relogioSimulado, monitor),
      gerenciador(relogioSimulado, spoolerCentral, monitor),
      escalonador(spoolerCentral, gerenciador, monitor, config.politica),
      verificador(config, relogioSimulado, gerenciador) {}

PrintFlow::~PrintFlow() {
    encerrar();
}

bool PrintFlow::podeIniciar(const Configuracao& configuracao, std::string& erro) {
    erro = validarConfiguracao(configuracao);
    if (!erro.empty()) return false;
    if (!configuracao.arquivoDeLog.empty()) {
        std::ofstream teste(configuracao.arquivoDeLog, std::ios::app);  // "app" não apaga o conteúdo
        if (!teste.is_open()) {
            erro = erroDoLog(configuracao.arquivoDeLog);
            return false;
        }
    }
    return true;
}

bool PrintFlow::iniciar(std::string* erro) {
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (fase == Fase::INICIADO) return true;
    if (fase != Fase::NOVO) {
        informar(erro, "o sistema já foi encerrado");
        return false;
    }

    // Primeiro o que pode falhar, ANTES de criar qualquer thread: se o usuário
    // pediu log ou exportação, não faz sentido rodar em silêncio sem eles.
    if (!config.arquivoDeLog.empty() && !monitor.abrirArquivoDeLog(config.arquivoDeLog)) {
        informar(erro, erroDoLog(config.arquivoDeLog));
        return false;
    }
    if (!config.arquivoPrometheus.empty()) {
        std::string motivo;
        if (!exportarPrometheus(config.arquivoPrometheus, &motivo)) {
            informar(erro, "não foi possível exportar as métricas: " + motivo);
            return false;
        }
    }

    fase = Fase::INICIADO;
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "iniciado | relógio: 1 s simulado = " + decimal(config.msReaisPorSegundoSimulado, 0) +
                          " ms reais | política " + nomeDaPolitica(config.politica) +
                          " | capacidade do spool " + std::to_string(config.capacidadeDoSpool));
    escalonador.iniciar();
    verificador.iniciar();
    if (!config.arquivoPrometheus.empty()) {
        threadExportacao = std::thread(&PrintFlow::executarExportacao, this);
    }
    return true;
}

// =============================================================================
// ENCERRAMENTO SEGURO
// A ordem importa: primeiro paramos quem PRODUZ trabalho, depois quem DESPACHA,
// por último quem IMPRIME. Cada passo acorda as threads que poderiam estar
// dormindo (semáforo ou variável de condição) antes de fazer join nelas.
// =============================================================================
void PrintFlow::encerrar() {
    {
        // Só uma chamada executa o encerramento. As outras dormem aqui até ele
        // terminar: quando encerrar() retorna, as threads realmente acabaram.
        std::unique_lock<std::mutex> trava(mutexCicloDeVida);
        cvCicloDeVida.wait(trava, [this] { return fase != Fase::ENCERRANDO; });
        if (fase == Fase::ENCERRADO) return;
        fase = Fase::ENCERRANDO;
    }
    // Os joins acontecem SEM a trava (mesma regra do resto do sistema).
    try {
        encerrarTudo();
    } catch (...) {
        mudarFase(Fase::INTERROMPIDO);  // quem estiver esperando acorda e tenta de novo
        throw;
    }
    mudarFase(Fase::ENCERRADO);
}

void PrintFlow::mudarFase(Fase novaFase) {
    // O aviso é feito COM a trava: quem acorda (talvez o destrutor) só continua
    // depois que esta thread terminou de usar a variável de condição.
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    fase = novaFase;
    cvCicloDeVida.notify_all();
}

void PrintFlow::encerrarTudo() {
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow", "encerrando: processos, escalonador e impressoras");

    // 1) Processos: não aceita novos e acorda quem está "trabalhando" entre envios.
    std::vector<Processo*> lista;
    {
        std::lock_guard<std::mutex> trava(mutexProcessos);
        aceitandoProcessos = false;
        for (auto& processo : processos) lista.push_back(processo.get());
    }
    for (Processo* processo : lista) processo->cancelar();

    // 2) Spooler: acorda produtores presos no semáforo 'vagas' e o escalonador
    //    preso no semáforo 'trabalhosProntos'.
    spoolerCentral.encerrar();
    for (Processo* processo : lista) processo->aguardarTermino();

    // 3) Verificador de saúde (heartbeat).
    verificador.encerrar();

    // 4) Escalonador: acorda se estiver esperando impressora livre.
    gerenciador.pararDespacho();
    escalonador.aguardarTermino();

    // 5) Impressoras: interrompe quem está imprimindo. Os trabalhos voltam
    //    para a fila com as páginas que faltam (nada se perde). Também espera
    //    as remoções de impressora/worker que estiverem em andamento.
    gerenciador.encerrarImpressoras();

    // 6) Exportação periódica (se estava ligada) + uma última exportação.
    {
        std::lock_guard<std::mutex> trava(mutexExportacao);
        pararExportacao = true;
    }
    cvExportacao.notify_all();
    if (threadExportacao.joinable()) {
        threadExportacao.join();
        exportarEAvisar();
    }

    FotoSpooler fotoFinal = spoolerCentral.foto();
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "encerrado: todas as threads terminaram | " + std::to_string(fotoFinal.concluidos.size()) +
                          " concluído(s), " + std::to_string(fotoFinal.fila.size()) + " preservado(s) na fila, " +
                          std::to_string(fotoFinal.dlq.size()) + " na DLQ");
}

// =============================================================================
// PROCESSOS
// =============================================================================
int PrintFlow::criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos,
                             std::string* erro) {
    const std::string invalido = validarProcesso(nome, pedidos);
    if (!invalido.empty()) {
        informar(erro, invalido);
        return 0;
    }
    std::lock_guard<std::mutex> trava(mutexProcessos);
    if (!aceitandoProcessos) {
        informar(erro, "o sistema não está aceitando processos");
        return 0;
    }
    int id = proximoIdProcesso++;
    std::string nomeFinal = nome.empty() ? "P" + std::to_string(id) : nome;
    auto processo = std::make_unique<Processo>(id, nomeFinal, std::move(pedidos), spoolerCentral,
                                               relogioSimulado, monitor);
    processo->iniciar();
    processos.push_back(std::move(processo));
    return id;
}

// =============================================================================
// WORKERS E IMPRESSORAS (apenas repassam para o GerenciadorImpressoras)
// =============================================================================
int PrintFlow::adicionarWorker(const std::string& nome) { return gerenciador.adicionarWorker(nome); }
bool PrintFlow::removerWorker(int idWorker) { return gerenciador.removerWorker(idWorker); }
bool PrintFlow::simularFalhaDoWorker(int idWorker) { return gerenciador.simularFalhaDoWorker(idWorker); }
bool PrintFlow::recuperarWorker(int idWorker) { return gerenciador.recuperarWorker(idWorker); }

int PrintFlow::adicionarImpressora(const std::string& nome, double velocidade, int idWorker) {
    // Confere antes de escolher o worker: um pedido inválido não pode criar um.
    if (!validarVelocidade(velocidade).empty() || !validarTexto("nome da impressora", nome).empty()) return 0;
    if (idWorker == 0) idWorker = gerenciador.primeiroWorkerOuNovo();
    return gerenciador.adicionarImpressora(nome, velocidade, idWorker);
}

bool PrintFlow::removerImpressora(int idImpressora, bool graciosa) {
    return gerenciador.removerImpressora(idImpressora, graciosa);
}
bool PrintFlow::falharImpressora(int idImpressora) { return gerenciador.falharImpressora(idImpressora); }
bool PrintFlow::repararImpressora(int idImpressora) { return gerenciador.repararImpressora(idImpressora); }

bool PrintFlow::reenviarDaDLQ(int idTrabalho, std::string& erro) {
    return spoolerCentral.reenviarDaDLQ(idTrabalho, erro);
}

// =============================================================================
// OBSERVABILIDADE
// =============================================================================
FotoSistema PrintFlow::foto(size_t quantidadeDeEventos) const {
    FotoSistema foto;
    foto.agora = relogioSimulado.agora();
    foto.msReaisPorSegundo = config.msReaisPorSegundoSimulado;
    foto.politica = config.politica;
    foto.monitoramentoAtivo = monitor.estaAtivo();
    foto.spooler = spoolerCentral.foto();
    foto.workers = gerenciador.foto();
    {
        std::lock_guard<std::mutex> trava(mutexProcessos);
        for (const auto& processo : processos) foto.processos.push_back(processo->foto());
    }
    foto.eventos = monitor.eventosRecentes(quantidadeDeEventos);
    foto.contagens = monitor.todasAsContagens();
    foto.paginasImpressas = monitor.totalDePaginasImpressas();
    return foto;
}

Metricas PrintFlow::metricas() const {
    return calcularMetricas(foto(0));
}

std::string PrintFlow::textoPrometheus() const {
    FotoSistema f = foto(0);
    return gerarTextoPrometheus(f, calcularMetricas(f));
}

bool PrintFlow::exportarPrometheus(const std::string& caminho, std::string* erro) const {
    // Escreve num arquivo temporário e depois renomeia: quem estiver lendo
    // (ex.: o textfile collector do node_exporter, que só lê "*.prom") nunca vê
    // um arquivo pela metade. O destino só é trocado depois que o temporário foi
    // gravado e FECHADO sem erro.
    static std::atomic<unsigned long long> contador{0};
    std::string temporario;
    std::string motivo;
    try {
        // A foto é tirada já com a trava: assim uma exportação com dados mais
        // antigos nunca sobrescreve outra mais nova.
        std::lock_guard<std::mutex> trava(mutexArquivoExportado);
        const std::string texto = textoPrometheus();

        // Nome único: outro PrintFlow (até em outro processo) pode estar
        // exportando para o mesmo destino.
        temporario = caminho + "." +
                     std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + "-" +
                     std::to_string(contador++) + ".tmp";
        std::ofstream arquivo(temporario, std::ios::trunc);
        if (!arquivo.is_open()) {
            motivo = "não foi possível criar '" + temporario + "' (a pasta existe e permite gravação?)";
            temporario.clear();  // nada foi criado, não há o que apagar
        } else {
            arquivo << texto;
            arquivo.close();  // grava o que estava no buffer; um erro aqui também conta
            if (!arquivo) {
                motivo = "falha ao gravar '" + temporario + "' (disco cheio?)";
            } else {
                std::error_code codigo;
                std::filesystem::rename(temporario, caminho, codigo);
                if (!codigo) return true;
                motivo = "não foi possível substituir '" + caminho + "': " + codigo.message();
            }
        }
    } catch (const std::exception& e) {
        motivo = std::string("erro ao exportar: ") + e.what();
    }
    if (!temporario.empty()) std::remove(temporario.c_str());
    informar(erro, motivo);
    return false;
}

void PrintFlow::exportarEAvisar() {
    std::string erro;
    if (exportarPrometheus(config.arquivoPrometheus, &erro)) {
        if (falhasSeguidasDeExportacao > 0) {
            monitor.registrar(TipoEvento::SISTEMA, "Prometheus",
                              "a exportação voltou a funcionar depois de " +
                                  std::to_string(falhasSeguidasDeExportacao) + " falha(s)");
        }
        falhasSeguidasDeExportacao = 0;
        return;
    }
    totalDeFalhasDeExportacao++;
    falhasSeguidasDeExportacao++;
    // Só a primeira falha de uma sequência vira evento, para não inundar o log.
    if (falhasSeguidasDeExportacao == 1) {
        monitor.registrar(TipoEvento::SISTEMA, "Prometheus",
                          "falha na exportação: " + erro + " | as próximas falhas seguidas só serão contadas");
    }
}

void PrintFlow::executarExportacao() {
    // iniciar() já fez a primeira exportação.
    const std::chrono::duration<double> intervalo(config.intervaloExportacao);
    std::unique_lock<std::mutex> trava(mutexExportacao);
    while (!cvExportacao.wait_for(trava, intervalo, [this] { return pararExportacao; })) {
        trava.unlock();
        exportarEAvisar();
        trava.lock();
    }
}
