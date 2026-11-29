#include "nucleo/PrintFlow.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "nucleo/Formatacao.hpp"

PrintFlow::PrintFlow(const Configuracao& configuracao)
    : config(configuracao),
      relogioSimulado(config.msReaisPorSegundoSimulado),
      monitor(relogioSimulado, config.maximoDeEventosGuardados, config.monitoramentoAtivo),
      spoolerCentral(config, relogioSimulado, monitor),
      gerenciador(relogioSimulado, spoolerCentral, monitor),
      escalonador(spoolerCentral, gerenciador, monitor, config.politica),
      verificador(config, relogioSimulado, gerenciador) {}

PrintFlow::~PrintFlow() {
    encerrar();
}

void PrintFlow::iniciar() {
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (iniciado || encerrado) return;
    iniciado = true;

    if (!config.arquivoDeLog.empty()) monitor.abrirArquivoDeLog(config.arquivoDeLog);
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "iniciado | relógio: 1 s simulado = " + decimal(config.msReaisPorSegundoSimulado, 0) +
                          " ms reais | política " + nomeDaPolitica(config.politica) +
                          " | capacidade do spool " + std::to_string(config.capacidadeDoSpool));
    escalonador.iniciar();
    verificador.iniciar();
    if (!config.arquivoPrometheus.empty()) {
        threadExportacao = std::thread(&PrintFlow::executarExportacao, this);
    }
}

// =============================================================================
// ENCERRAMENTO SEGURO
// A ordem importa: primeiro paramos quem PRODUZ trabalho, depois quem DESPACHA,
// por último quem IMPRIME. Cada passo acorda as threads que poderiam estar
// dormindo (semáforo ou variável de condição) antes de fazer join nelas.
// =============================================================================
void PrintFlow::encerrar() {
    {
        std::lock_guard<std::mutex> trava(mutexCicloDeVida);
        if (encerrado) return;
        encerrado = true;
    }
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
    //    para a fila com as páginas que faltam (nada se perde).
    gerenciador.encerrarImpressoras();

    // 6) Exportação periódica (se estava ligada) + uma última exportação.
    {
        std::lock_guard<std::mutex> trava(mutexExportacao);
        pararExportacao = true;
    }
    cvExportacao.notify_all();
    if (threadExportacao.joinable()) threadExportacao.join();
    if (!config.arquivoPrometheus.empty()) exportarPrometheus(config.arquivoPrometheus);

    FotoSpooler fotoFinal = spoolerCentral.foto();
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "encerrado: todas as threads terminaram | " + std::to_string(fotoFinal.concluidos.size()) +
                          " concluído(s), " + std::to_string(fotoFinal.fila.size()) + " preservado(s) na fila, " +
                          std::to_string(fotoFinal.dlq.size()) + " na DLQ");
}

// =============================================================================
// PROCESSOS
// =============================================================================
int PrintFlow::criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos) {
    std::lock_guard<std::mutex> trava(mutexProcessos);
    if (!aceitandoProcessos) return 0;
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
    if (idWorker == 0) {
        idWorker = gerenciador.idDoPrimeiroWorker();
        if (idWorker == 0) idWorker = gerenciador.adicionarWorker("");  // cria "worker-1"
    }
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

bool PrintFlow::exportarPrometheus(const std::string& caminho) const {
    // Escreve num arquivo temporário e depois renomeia: quem estiver lendo
    // (ex.: o textfile collector do node_exporter) nunca vê um arquivo pela metade.
    const std::string temporario = caminho + ".tmp";
    {
        std::ofstream arquivo(temporario, std::ios::trunc);
        if (!arquivo.is_open()) return false;
        arquivo << textoPrometheus();
    }
    std::error_code erro;
    std::filesystem::rename(temporario, caminho, erro);
    return !erro;
}

void PrintFlow::executarExportacao() {
    std::unique_lock<std::mutex> trava(mutexExportacao);
    while (!pararExportacao) {
        trava.unlock();
        exportarPrometheus(config.arquivoPrometheus);
        trava.lock();
        cvExportacao.wait_for(trava, std::chrono::duration<double>(config.intervaloExportacao),
                              [this] { return pararExportacao; });
    }
}
