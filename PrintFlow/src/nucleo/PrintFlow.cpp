#include "nucleo/PrintFlow.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"

namespace {
const Configuracao& exigirValida(const Configuracao& configuracao) {
    const std::string erro = validarConfiguracao(configuracao);
    if (!erro.empty()) throw std::invalid_argument("configuração inválida: " + erro);
    return configuracao;
}
}

PrintFlow::PrintFlow(const Configuracao& configuracao)
    : config(exigirValida(configuracao)),
      relogioSimulado(config.msReaisPorSegundoSimulado),
      monitor(relogioSimulado, config.maximoDeEventosGuardados, config.monitoramentoAtivo),
      spooler(config, relogioSimulado, monitor),
      gerenciador(relogioSimulado, spooler, monitor),
      escalonador(spooler, gerenciador, monitor, config.politica),
      verificador(config, relogioSimulado, gerenciador) {}

PrintFlow::~PrintFlow() {
    encerrar();
}

void PrintFlow::iniciar() {
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (iniciado || encerrado) return;

    if (!config.arquivoDeLog.empty() && !monitor.abrirArquivoDeLog(config.arquivoDeLog)) {
        throw std::runtime_error("não foi possível abrir o arquivo de log '" + config.arquivoDeLog + "'");
    }
    if (!config.arquivoPrometheus.empty() && !exportarPrometheus(config.arquivoPrometheus)) {
        throw std::runtime_error("não foi possível exportar as métricas para '" + config.arquivoPrometheus + "'");
    }

    iniciado = true;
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

void PrintFlow::encerrar() {
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (encerrado) return;
    encerrado = true;

    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow", "encerrando: processos, escalonador e impressoras");
    encerrarProcessos();
    verificador.encerrar();
    gerenciador.encerrar();
    escalonador.aguardarTermino();
    encerrarExportacao();

    const FotoSpooler resultado = spooler.foto();
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "encerrado: todas as threads terminaram | " + std::to_string(resultado.concluidos.size()) +
                          " concluído(s), " + std::to_string(resultado.fila.size()) +
                          " preservado(s) na fila, " + std::to_string(resultado.dlq.size()) + " na DLQ");
}

void PrintFlow::encerrarProcessos() {
    std::lock_guard<std::mutex> trava(mutexProcessos);
    aceitandoProcessos = false;
    for (const auto& processo : processos) processo->cancelar();
    spooler.encerrar();
    for (const auto& processo : processos) processo->aguardarTermino();
}

int PrintFlow::criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos) {
    if (!validarProcesso(nome, pedidos).empty()) return 0;

    std::lock_guard<std::mutex> trava(mutexProcessos);
    if (!aceitandoProcessos) return 0;

    const int id = static_cast<int>(processos.size()) + 1;
    const std::string nomeFinal = nome.empty() ? "P" + std::to_string(id) : nome;
    processos.push_back(std::make_unique<Processo>(id, nomeFinal, std::move(pedidos), spooler,
                                                   relogioSimulado, monitor));
    processos.back()->iniciar();
    return id;
}

FotoSistema PrintFlow::foto(size_t quantidadeDeEventos) const {
    FotoSistema foto;
    foto.agora = relogioSimulado.agora();
    foto.msReaisPorSegundo = config.msReaisPorSegundoSimulado;
    foto.politica = config.politica;
    foto.monitoramentoAtivo = monitor.estaAtivo();
    foto.spooler = spooler.foto();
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

std::string PrintFlow::textoPrometheus() const {
    const FotoSistema atual = foto(0);
    return gerarTextoPrometheus(atual, calcularMetricas(atual));
}

bool PrintFlow::exportarPrometheus(const std::string& caminho) const {
    std::lock_guard<std::mutex> trava(mutexArquivo);
    try {
        const std::filesystem::path destino(caminho);
        const std::filesystem::path temporario(caminho + ".tmp");
        std::ofstream arquivo(temporario, std::ios::trunc);
        arquivo << textoPrometheus();
        arquivo.close();

        std::error_code erro;
        if (arquivo) std::filesystem::rename(temporario, destino, erro);
        const bool exportou = arquivo && !erro;
        if (!exportou) std::filesystem::remove(temporario, erro);
        return exportou;
    } catch (const std::exception&) {
        return false;
    }
}

void PrintFlow::executarExportacao() {
    const std::chrono::duration<double> intervalo(config.intervaloExportacao);
    std::unique_lock<std::mutex> trava(mutexExportacao);
    bool funcionava = true;
    bool parar = false;
    while (!parar) {
        parar = cvExportacao.wait_for(trava, intervalo, [this] { return pararExportacao; });
        const bool funciona = exportarPrometheus(config.arquivoPrometheus);
        if (funcionava && !funciona) {
            monitor.registrar(TipoEvento::SISTEMA, "Prometheus",
                              "falha ao exportar as métricas para '" + config.arquivoPrometheus + "'");
        }
        funcionava = funciona;
    }
}

void PrintFlow::encerrarExportacao() {
    {
        std::lock_guard<std::mutex> trava(mutexExportacao);
        pararExportacao = true;
    }
    cvExportacao.notify_all();
    if (threadExportacao.joinable()) threadExportacao.join();
}
