#include "nucleo/VerificadorDeSaude.hpp"

#include <algorithm>

#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"

VerificadorDeSaude::VerificadorDeSaude(const Configuracao& config, const Relogio& relogio,
                                       GerenciadorImpressoras& gerenciador)
    : config(config), relogio(relogio), gerenciador(gerenciador) {}

VerificadorDeSaude::~VerificadorDeSaude() {
    encerrar();
}

void VerificadorDeSaude::iniciar() {
    thread = std::thread(&VerificadorDeSaude::executar, this);
}

void VerificadorDeSaude::encerrar() {
    {
        std::lock_guard<std::mutex> trava(mutex);
        parar = true;
    }
    cv.notify_all();
    if (thread.joinable()) thread.join();
}

void VerificadorDeSaude::executar() {
    std::unique_lock<std::mutex> trava(mutex);
    while (!cv.wait_for(trava, relogio.paraDuracaoReal(config.intervaloHeartbeat), [this] { return parar; })) {
        verificarUmaVez();
    }
}

void VerificadorDeSaude::verificarUmaVez() {
    for (const SaudeDoWorker& worker : gerenciador.coletarHeartbeats()) {
        const EstadoWorker novoEstado = proximoEstado(worker);
        if (novoEstado != worker.estado) {
            gerenciador.mudarEstadoDoWorker(worker.id, novoEstado,
                                            "último heartbeat há " + segundos(worker.atraso));
        }
    }
}

EstadoWorker VerificadorDeSaude::proximoEstado(const SaudeDoWorker& worker) {
    if (worker.estado == EstadoWorker::ONLINE || worker.estado == EstadoWorker::DEGRADED) {
        if (worker.atraso > config.timeoutOffline) return EstadoWorker::OFFLINE;
        if (worker.atraso > config.limiteDegradado) return EstadoWorker::DEGRADED;
        return EstadoWorker::ONLINE;
    }

    if (worker.atraso > std::min(config.limiteDegradado, config.timeoutOffline)) return EstadoWorker::OFFLINE;

    if (worker.estado == EstadoWorker::OFFLINE) {
        heartbeatsSeguidos[worker.id] = 1;
        return EstadoWorker::RECOVERING;
    }
    const int seguidos = ++heartbeatsSeguidos[worker.id];
    return seguidos >= config.heartbeatsParaRecuperar ? EstadoWorker::ONLINE : EstadoWorker::RECOVERING;
}
