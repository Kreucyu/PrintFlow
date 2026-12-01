#include "nucleo/VerificadorDeSaude.hpp"

#include <algorithm>
#include <string>

#include "nucleo/Formatacao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"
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
    while (true) {
        // Dorme um intervalo de heartbeat. Acorda antes se for encerrado.
        // (wait_for com predicado: nada de busy waiting.)
        cv.wait_for(trava, relogio.paraDuracaoReal(config.intervaloHeartbeat), [this] { return parar; });
        if (parar) return;

        trava.unlock();  // não precisamos desta trava para verificar
        verificarUmaVez();
        trava.lock();
    }
}

void VerificadorDeSaude::verificarUmaVez() {
    const double agora = relogio.agora();

    for (SaudeDoWorker worker : gerenciador.lerSaudeDosWorkers()) {
        // ----- 1) Heartbeat simulado: worker saudável "responde" -------------
        if (!worker.falhaSimulada) {
            gerenciador.registrarHeartbeat(worker.id, agora);
            worker.ultimoHeartbeat = agora;
        }

        // ----- 2) Atraso desde o último heartbeat ------------------------------
        // "Respondeu" exige estar dentro dos DOIS limites. Se timeoutOffline for
        // menor que limiteDegradado, olhar só para limiteDegradado faria um
        // worker mudo sair de OFFLINE sem ter mandado nenhum heartbeat.
        const double atraso = agora - worker.ultimoHeartbeat;
        const bool respondeu = atraso <= std::min(config.limiteDegradado, config.timeoutOffline);
        std::string motivo = respondeu ? "heartbeat em dia" : "sem heartbeat há " + segundos(atraso);

        // ----- 3) Máquina de estados ---------------------------------------------
        EstadoWorker novoEstado = worker.estado;
        switch (worker.estado) {
            case EstadoWorker::ONLINE:
                if (atraso > config.timeoutOffline) novoEstado = EstadoWorker::OFFLINE;
                else if (atraso > config.limiteDegradado) novoEstado = EstadoWorker::DEGRADED;
                break;

            case EstadoWorker::DEGRADED:
                if (atraso > config.timeoutOffline) novoEstado = EstadoWorker::OFFLINE;
                else if (respondeu) novoEstado = EstadoWorker::ONLINE;
                break;

            case EstadoWorker::OFFLINE:
                if (respondeu) {
                    novoEstado = EstadoWorker::RECOVERING;
                    heartbeatsSeguidos[worker.id] = 1;
                    motivo = "voltou a mandar heartbeat";
                }
                break;

            case EstadoWorker::RECOVERING:
                if (!respondeu) {
                    novoEstado = EstadoWorker::OFFLINE;  // caiu de novo durante a recuperação
                } else {
                    int seguidos = ++heartbeatsSeguidos[worker.id];
                    if (seguidos >= config.heartbeatsParaRecuperar) {
                        novoEstado = EstadoWorker::ONLINE;
                        motivo = std::to_string(seguidos) + " heartbeats seguidos";
                    }
                }
                break;
        }

        if (novoEstado != worker.estado) {
            gerenciador.mudarEstadoDoWorker(worker.id, novoEstado, motivo);
        }
    }
}
