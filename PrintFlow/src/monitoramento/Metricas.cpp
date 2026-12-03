#include "monitoramento/Metricas.hpp"

#include <sstream>

Metricas calcularMetricas(const FotoSistema& foto) {
    Metricas m;
    m.recebidos = foto.contagem(TipoEvento::TRABALHO_RECEBIDO);
    m.concluidos = foto.contagem(TipoEvento::TRABALHO_CONCLUIDO);
    m.falhos = foto.contagem(TipoEvento::TRABALHO_NA_DLQ);
    m.rejeitados = foto.contagem(TipoEvento::TRABALHO_REJEITADO);
    m.interrupcoes = foto.contagem(TipoEvento::TRABALHO_INTERROMPIDO);
    m.devolvidos = foto.contagem(TipoEvento::TRABALHO_DEVOLVIDO);
    m.reenviados = foto.contagem(TipoEvento::TRABALHO_REENVIADO);
    m.quedasDeWorker = foto.contagem(TipoEvento::WORKER_OFFLINE);
    m.recuperacoesDeWorker = foto.contagem(TipoEvento::WORKER_RECUPERADO);
    m.paginasImpressas = foto.paginasImpressas;

    m.tamanhoDaFila = static_cast<int>(foto.spooler.fila.size());
    m.picoDaFila = foto.spooler.picoDaFila;
    m.pendentes = foto.spooler.ocupacao;
    m.capacidade = foto.spooler.capacidade;
    m.naDLQ = static_cast<int>(foto.spooler.dlq.size());

    int impressorasUtilizaveis = 0;
    double somaUtilizacao = 0.0;
    for (const FotoWorker& worker : foto.workers) {
        const bool online = worker.estado == EstadoWorker::ONLINE;
        m.workersTotal++;
        if (online) m.workersOnline++;
        else m.workersIndisponiveis++;

        for (const FotoImpressora& impressora : worker.impressoras) {
            if (impressora.estado == EstadoImpressora::ENCERRANDO) continue;
            const bool comFalha = impressora.estado == EstadoImpressora::COM_FALHA;
            const bool ocupada = impressora.trabalho.has_value();
            const bool utilizavel = online && !comFalha;

            m.impressorasAtivas++;
            somaUtilizacao += impressora.utilizacao;
            if (ocupada) m.impressorasOcupadas++;
            if (comFalha) m.impressorasComFalha++;
            if (utilizavel) impressorasUtilizaveis++;
            if (utilizavel && !ocupada) m.impressorasLivres++;
        }
    }
    m.emExecucao = m.impressorasOcupadas;
    if (m.impressorasAtivas > 0) m.utilizacaoMedia = somaUtilizacao / m.impressorasAtivas;

    if (impressorasUtilizaveis == 0) m.saude = SaudeGeral::OFFLINE;
    else if (m.workersIndisponiveis > 0 || m.impressorasComFalha > 0 || m.naDLQ > 0) m.saude = SaudeGeral::DEGRADADO;
    else m.saude = SaudeGeral::OPERANDO;

    m.tempos = calcularResumo(foto.spooler.concluidos);
    if (foto.agora > 0.0) m.throughputPorMinuto = m.tempos.quantidade / foto.agora * 60.0;
    return m;
}

namespace {
std::string rotulo(const std::string& nome, const std::string& valor) {
    std::string escapado;
    for (char c : valor) {
        if (c == '\\' || c == '"') escapado += '\\';
        if (c == '\n') escapado += "\\n";
        else escapado += c;
    }
    return nome + "=\"" + escapado + "\"";
}
}

std::string gerarTextoPrometheus(const FotoSistema& foto, const Metricas& m) {
    std::ostringstream s;
    s.precision(10);

    const auto cabecalho = [&](const std::string& nome, const std::string& tipo, const std::string& ajuda) {
        s << "# HELP " << nome << ' ' << ajuda << '\n' << "# TYPE " << nome << ' ' << tipo << '\n';
    };
    const auto contador = [&](const std::string& nome, const std::string& ajuda, long long valor) {
        cabecalho(nome, "counter", ajuda);
        s << nome << ' ' << static_cast<double>(valor) << '\n';
    };
    const auto medidor = [&](const std::string& nome, const std::string& ajuda, double valor) {
        cabecalho(nome, "gauge", ajuda);
        s << nome << ' ' << valor << '\n';
    };
    const auto porImpressora = [&](const std::string& nome, const std::string& tipo, const std::string& ajuda,
                                   auto valorDe) {
        cabecalho(nome, tipo, ajuda);
        for (const FotoWorker& worker : foto.workers) {
            for (const FotoImpressora& impressora : worker.impressoras) {
                s << nome << '{' << rotulo("printer", impressora.nome) << ',' << rotulo("worker", worker.nome)
                  << "} " << valorDe(impressora) << '\n';
            }
        }
    };

    contador("printflow_jobs_received_total", "Trabalhos aceitos pelo spool.", m.recebidos);
    contador("printflow_jobs_completed_total", "Trabalhos concluidos.", m.concluidos);
    contador("printflow_jobs_failed_total", "Trabalhos enviados para a DLQ.", m.falhos);
    contador("printflow_jobs_rejected_total", "Trabalhos rejeitados por spool cheio (backpressure).", m.rejeitados);
    contador("printflow_job_interruptions_total", "Interrupcoes de impressao.", m.interrupcoes);
    contador("printflow_jobs_requeued_total", "Trabalhos devolvidos para a fila.", m.devolvidos);
    contador("printflow_worker_failures_total", "Vezes que um worker ficou OFFLINE.", m.quedasDeWorker);
    contador("printflow_worker_recoveries_total", "Vezes que um worker se recuperou.", m.recuperacoesDeWorker);
    contador("printflow_pages_printed_total", "Paginas confirmadas.", m.paginasImpressas);

    medidor("printflow_queue_size", "Trabalhos PRONTOS na fila.", m.tamanhoDaFila);
    medidor("printflow_queue_peak", "Maior tamanho que a fila ja teve.", m.picoDaFila);
    medidor("printflow_spool_pending_jobs", "Trabalhos dentro do spool (fila + imprimindo).", m.pendentes);
    medidor("printflow_spool_capacity", "Capacidade maxima do spool.", m.capacidade);
    medidor("printflow_jobs_in_progress", "Trabalhos sendo impressos agora.", m.emExecucao);
    medidor("printflow_dlq_size", "Trabalhos na Dead Letter Queue.", m.naDLQ);
    medidor("printflow_active_printers", "Impressoras cadastradas (nao encerrando).", m.impressorasAtivas);
    medidor("printflow_busy_printers", "Impressoras imprimindo.", m.impressorasOcupadas);
    medidor("printflow_failed_printers", "Impressoras COM_FALHA.", m.impressorasComFalha);
    medidor("printflow_active_workers", "Workers ONLINE.", m.workersOnline);
    medidor("printflow_unavailable_workers", "Workers DEGRADED, OFFLINE ou RECOVERING.", m.workersIndisponiveis);
    medidor("printflow_wait_time_avg_seconds", "Tempo medio de espera (segundos simulados).", m.tempos.esperaMedia);
    medidor("printflow_turnaround_time_avg_seconds", "Tempo medio de retorno (segundos simulados).", m.tempos.retornoMedio);
    medidor("printflow_throughput_jobs_per_minute", "Trabalhos concluidos por minuto simulado.", m.throughputPorMinuto);
    medidor("printflow_simulated_time_seconds", "Relogio da simulacao.", foto.agora);

    cabecalho("printflow_worker_status", "gauge", "1 para o estado atual do worker, 0 para os demais.");
    for (const FotoWorker& worker : foto.workers) {
        for (EstadoWorker estado : {EstadoWorker::ONLINE, EstadoWorker::DEGRADED, EstadoWorker::OFFLINE,
                                    EstadoWorker::RECOVERING}) {
            s << "printflow_worker_status{" << rotulo("worker", worker.nome) << ','
              << rotulo("state", nomeDoEstado(estado)) << "} " << (worker.estado == estado ? 1 : 0) << '\n';
        }
    }
    cabecalho("printflow_worker_heartbeat_age_seconds", "gauge", "Segundos simulados desde o ultimo heartbeat.");
    for (const FotoWorker& worker : foto.workers) {
        s << "printflow_worker_heartbeat_age_seconds{" << rotulo("worker", worker.nome) << "} "
          << worker.atrasoDoHeartbeat << '\n';
    }

    porImpressora("printflow_printer_utilization", "gauge",
                  "Fracao do tempo em que a impressora esteve ocupada (0 a 1).",
                  [](const FotoImpressora& i) { return i.utilizacao; });
    porImpressora("printflow_printer_busy", "gauge", "1 se a impressora esta imprimindo.",
                  [](const FotoImpressora& i) { return i.trabalho.has_value() ? 1 : 0; });
    porImpressora("printflow_printer_pages_printed_total", "counter", "Paginas confirmadas por impressora.",
                  [](const FotoImpressora& i) { return i.paginasImpressas; });
    return s.str();
}
