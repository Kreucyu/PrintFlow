#include "monitoramento/Metricas.hpp"

#include <sstream>

Metricas calcularMetricas(const FotoSistema& foto) {
    Metricas m;

    auto contar = [&](TipoEvento tipo) -> long long {
        auto item = foto.contagens.find(tipo);
        return item == foto.contagens.end() ? 0 : item->second;
    };

    // ----- Contadores: vêm dos EVENTOS -------------------------------------------
    m.recebidos = contar(TipoEvento::TRABALHO_RECEBIDO);
    m.concluidos = contar(TipoEvento::TRABALHO_CONCLUIDO);
    m.falhos = contar(TipoEvento::TRABALHO_NA_DLQ);
    m.rejeitados = contar(TipoEvento::TRABALHO_REJEITADO);
    m.interrupcoes = contar(TipoEvento::TRABALHO_INTERROMPIDO);
    m.devolvidos = contar(TipoEvento::TRABALHO_DEVOLVIDO);
    m.reenviados = contar(TipoEvento::TRABALHO_REENVIADO);
    m.quedasDeWorker = contar(TipoEvento::WORKER_OFFLINE);
    m.recuperacoesDeWorker = contar(TipoEvento::WORKER_RECUPERADO);
    m.paginasImpressas = foto.paginasImpressas;

    // ----- Medidores: vêm do ESTADO ATUAL ------------------------------------------
    m.tamanhoDaFila = static_cast<int>(foto.spooler.fila.size());
    m.picoDaFila = foto.spooler.picoDaFila;
    m.pendentes = foto.spooler.ocupacao;
    m.capacidade = foto.spooler.capacidade;
    m.naDLQ = static_cast<int>(foto.spooler.dlq.size());

    double somaUtilizacao = 0.0;
    for (const FotoWorker& worker : foto.workers) {
        m.workersTotal++;
        if (worker.estado == EstadoWorker::ONLINE) m.workersOnline++;
        else m.workersIndisponiveis++;

        for (const FotoImpressora& impressora : worker.impressoras) {
            if (impressora.estado == EstadoImpressora::ENCERRANDO) continue;
            m.impressorasAtivas++;
            somaUtilizacao += impressora.utilizacao;
            if (impressora.trabalho.has_value()) m.impressorasOcupadas++;
            if (worker.estado == EstadoWorker::ONLINE &&
                (impressora.estado == EstadoImpressora::DISPONIVEL ||
                 impressora.estado == EstadoImpressora::IMPRIMINDO)) {
                m.impressorasUtilizaveis++;
            }
            if (impressora.estado == EstadoImpressora::COM_FALHA) {
                m.impressorasComFalha++;
            } else if (impressora.estado == EstadoImpressora::DISPONIVEL && !impressora.trabalho.has_value() &&
                       worker.estado == EstadoWorker::ONLINE) {
                m.impressorasLivres++;
            }
        }
    }
    m.emExecucao = m.impressorasOcupadas;
    m.utilizacaoMedia = m.impressorasAtivas > 0 ? somaUtilizacao / m.impressorasAtivas : 0.0;

    // ----- Saúde geral --------------------------------------------------------------
    if (m.impressorasUtilizaveis == 0) m.saude = SaudeGeral::OFFLINE;
    else if (m.workersIndisponiveis > 0 || m.impressorasComFalha > 0 || m.naDLQ > 0) m.saude = SaudeGeral::DEGRADADO;
    else m.saude = SaudeGeral::OPERANDO;

    // ----- Desempenho ----------------------------------------------------------------
    m.tempos = calcularResumo(foto.spooler.concluidos);
    m.throughputPorMinuto =
        foto.agora > 0.0 ? static_cast<double>(foto.spooler.concluidos.size()) / foto.agora * 60.0 : 0.0;
    return m;
}

// =============================================================================
// Exportação no formato texto do Prometheus
// =============================================================================
namespace {

std::string escaparRotulo(const std::string& texto) {
    std::string resultado;
    for (char c : texto) {
        if (c == '\\') resultado += "\\\\";
        else if (c == '"') resultado += "\\\"";
        else if (c == '\n') resultado += "\\n";
        else resultado += c;
    }
    return resultado;
}

void cabecalho(std::ostringstream& saida, const std::string& nome, const std::string& tipo,
               const std::string& ajuda) {
    saida << "# HELP " << nome << ' ' << ajuda << '\n';
    saida << "# TYPE " << nome << ' ' << tipo << '\n';
}

void serie(std::ostringstream& saida, const std::string& nome, const std::string& tipo,
           const std::string& ajuda, double valor) {
    cabecalho(saida, nome, tipo, ajuda);
    saida << nome << ' ' << valor << '\n';
}

}  // namespace

std::string gerarTextoPrometheus(const FotoSistema& foto, const Metricas& m) {
    std::ostringstream s;
    s.precision(10);

    // ----- Contadores -------------------------------------------------------------
    serie(s, "printflow_jobs_received_total", "counter", "Trabalhos aceitos pelo spool.", static_cast<double>(m.recebidos));
    serie(s, "printflow_jobs_completed_total", "counter", "Trabalhos concluidos.", static_cast<double>(m.concluidos));
    serie(s, "printflow_jobs_failed_total", "counter", "Trabalhos enviados para a DLQ.", static_cast<double>(m.falhos));
    serie(s, "printflow_jobs_rejected_total", "counter", "Trabalhos rejeitados por spool cheio (backpressure).", static_cast<double>(m.rejeitados));
    serie(s, "printflow_job_interruptions_total", "counter", "Interrupcoes de impressao.", static_cast<double>(m.interrupcoes));
    serie(s, "printflow_jobs_requeued_total", "counter", "Trabalhos devolvidos para a fila.", static_cast<double>(m.devolvidos));
    serie(s, "printflow_worker_failures_total", "counter", "Vezes que um worker ficou OFFLINE.", static_cast<double>(m.quedasDeWorker));
    serie(s, "printflow_worker_recoveries_total", "counter", "Vezes que um worker se recuperou.", static_cast<double>(m.recuperacoesDeWorker));
    serie(s, "printflow_pages_printed_total", "counter", "Paginas confirmadas.", static_cast<double>(m.paginasImpressas));

    // ----- Medidores ----------------------------------------------------------------
    serie(s, "printflow_queue_size", "gauge", "Trabalhos PRONTOS na fila.", m.tamanhoDaFila);
    serie(s, "printflow_queue_peak", "gauge", "Maior tamanho que a fila ja teve.", m.picoDaFila);
    serie(s, "printflow_spool_pending_jobs", "gauge", "Trabalhos dentro do spool (fila + imprimindo).", m.pendentes);
    serie(s, "printflow_spool_capacity", "gauge", "Capacidade maxima do spool.", m.capacidade);
    serie(s, "printflow_jobs_in_progress", "gauge", "Trabalhos sendo impressos agora.", m.emExecucao);
    serie(s, "printflow_dlq_size", "gauge", "Trabalhos na Dead Letter Queue.", m.naDLQ);
    serie(s, "printflow_active_printers", "gauge", "Impressoras cadastradas (nao encerrando).", m.impressorasAtivas);
    serie(s, "printflow_busy_printers", "gauge", "Impressoras imprimindo.", m.impressorasOcupadas);
    serie(s, "printflow_failed_printers", "gauge", "Impressoras COM_FALHA.", m.impressorasComFalha);
    serie(s, "printflow_active_workers", "gauge", "Workers ONLINE.", m.workersOnline);
    serie(s, "printflow_unavailable_workers", "gauge", "Workers DEGRADED, OFFLINE ou RECOVERING.", m.workersIndisponiveis);
    serie(s, "printflow_wait_time_avg_seconds", "gauge", "Tempo medio de espera (segundos simulados).", m.tempos.esperaMedia);
    serie(s, "printflow_turnaround_time_avg_seconds", "gauge", "Tempo medio de retorno (segundos simulados).", m.tempos.retornoMedio);
    serie(s, "printflow_throughput_jobs_per_minute", "gauge", "Trabalhos concluidos por minuto simulado.", m.throughputPorMinuto);
    serie(s, "printflow_simulated_time_seconds", "gauge", "Relogio da simulacao.", foto.agora);

    // ----- Séries com rótulos (uma linha por worker/impressora) ---------------------
    cabecalho(s, "printflow_worker_status", "gauge", "1 para o estado atual do worker, 0 para os demais.");
    const EstadoWorker estados[] = {EstadoWorker::ONLINE, EstadoWorker::DEGRADED, EstadoWorker::OFFLINE,
                                    EstadoWorker::RECOVERING};
    for (const FotoWorker& worker : foto.workers) {
        for (EstadoWorker estado : estados) {
            s << "printflow_worker_status{worker=\"" << escaparRotulo(worker.nome) << "\",state=\""
              << nomeDoEstado(estado) << "\"} " << (worker.estado == estado ? 1 : 0) << '\n';
        }
    }
    cabecalho(s, "printflow_worker_heartbeat_age_seconds", "gauge", "Segundos simulados desde o ultimo heartbeat.");
    for (const FotoWorker& worker : foto.workers) {
        s << "printflow_worker_heartbeat_age_seconds{worker=\"" << escaparRotulo(worker.nome) << "\"} "
          << worker.atrasoDoHeartbeat << '\n';
    }
    cabecalho(s, "printflow_printer_utilization", "gauge", "Fracao do tempo em que a impressora esteve ocupada (0 a 1).");
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            s << "printflow_printer_utilization{printer=\"" << escaparRotulo(impressora.nome) << "\",worker=\""
              << escaparRotulo(worker.nome) << "\"} " << impressora.utilizacao << '\n';
        }
    }
    cabecalho(s, "printflow_printer_busy", "gauge", "1 se a impressora esta imprimindo.");
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            s << "printflow_printer_busy{printer=\"" << escaparRotulo(impressora.nome) << "\",worker=\""
              << escaparRotulo(worker.nome) << "\"} " << (impressora.trabalho.has_value() ? 1 : 0) << '\n';
        }
    }
    cabecalho(s, "printflow_printer_pages_printed_total", "counter", "Paginas confirmadas por impressora.");
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            s << "printflow_printer_pages_printed_total{printer=\"" << escaparRotulo(impressora.nome)
              << "\",worker=\"" << escaparRotulo(worker.nome) << "\"} " << impressora.paginasImpressas << '\n';
        }
    }
    return s.str();
}
