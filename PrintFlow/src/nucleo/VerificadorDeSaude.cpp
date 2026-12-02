// =====================================================================================================
// ARQUIVO: VerificadorDeSaude.cpp
//
// Máquina de estados do worker (atraso = há quanto tempo não chega heartbeat):
//
//   ONLINE/DEGRADED:  atraso > timeoutOffline  -> OFFLINE      (trabalhos voltam para a fila)
//                     atraso > limiteDegradado -> DEGRADED     (não recebe trabalho novo)
//                     senão                    -> ONLINE
//   OFFLINE:          voltou a responder       -> RECOVERING   (conta 1 heartbeat)
//   RECOVERING:       N heartbeats seguidos    -> ONLINE       (impressoras reiniciadas)
//                     atrasou de novo          -> OFFLINE
// =====================================================================================================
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

// [SO: THREAD] Cria a thread do verificador.
void VerificadorDeSaude::iniciar() {
    thread = std::thread(&VerificadorDeSaude::executar, this);
}

void VerificadorDeSaude::encerrar() {
    {
        // [SO: MUTEX] Muda a flag "parar" com a trava (a mesma que a thread usa para conferir a flag).
        std::lock_guard<std::mutex> trava(mutex);
        parar = true;
    }
    // [SO: MONITOR] Signal: acorda a thread se ela estiver dormindo no wait_for.
    cv.notify_all();
    // [SO: JOIN] Espera a thread terminar.
    if (thread.joinable()) thread.join();
}

// -----------------------------------------------------------------------------------------------------
// executar: o laço periódico.
// -----------------------------------------------------------------------------------------------------
void VerificadorDeSaude::executar() {
    std::unique_lock<std::mutex> trava(mutex);
    // [SO: MONITOR] wait_for(tempo, condição) dorme por até "intervaloHeartbeat" OU até "parar" ficar true.
    // Devolve o valor da condição: false = acordou pelo TEMPO (hora de verificar); true = pediram para parar.
    // ≈ obj.wait(timeout) (Java) / Monitor.Wait(obj, timeout) (C#), com a condição conferida no despertar.
    while (!cv.wait_for(trava, relogio.paraDuracaoReal(config.intervaloHeartbeat), [this] { return parar; })) {
        verificarUmaVez();
    }
}

// Uma rodada: pega os heartbeats e aplica as mudanças de estado.
void VerificadorDeSaude::verificarUmaVez() {
    for (const SaudeDoWorker& worker : gerenciador.coletarHeartbeats()) {
        const EstadoWorker novoEstado = proximoEstado(worker);
        if (novoEstado != worker.estado) {
            gerenciador.mudarEstadoDoWorker(worker.id, novoEstado,
                                            "último heartbeat há " + segundos(worker.atraso));
        }
    }
}

// -----------------------------------------------------------------------------------------------------
// proximoEstado: a regra da máquina de estados (ver o quadro no topo do arquivo).
// -----------------------------------------------------------------------------------------------------
EstadoWorker VerificadorDeSaude::proximoEstado(const SaudeDoWorker& worker) {
    // Worker "em serviço" (ONLINE ou DEGRADED): o estado depende só do tamanho do atraso.
    if (worker.estado == EstadoWorker::ONLINE || worker.estado == EstadoWorker::DEGRADED) {
        if (worker.atraso > config.timeoutOffline) return EstadoWorker::OFFLINE;
        if (worker.atraso > config.limiteDegradado) return EstadoWorker::DEGRADED;
        return EstadoWorker::ONLINE;
    }

    // Worker fora de serviço (OFFLINE ou RECOVERING) que AINDA está atrasado: continua/volta a OFFLINE.
    if (worker.atraso > std::min(config.limiteDegradado, config.timeoutOffline)) return EstadoWorker::OFFLINE;

    // Estava OFFLINE e voltou a responder: começa a recuperação, já com 1 heartbeat contado.
    if (worker.estado == EstadoWorker::OFFLINE) {
        heartbeatsSeguidos[worker.id] = 1;
        return EstadoWorker::RECOVERING;
    }
    // Está em RECOVERING e respondeu de novo: conta mais um. Com heartbeats suficientes, volta a ONLINE.
    // [C++] "++heartbeatsSeguidos[id]" soma 1 e devolve o novo valor (o map cria a chave com 0 se não existir).
    const int seguidos = ++heartbeatsSeguidos[worker.id];
    return seguidos >= config.heartbeatsParaRecuperar ? EstadoWorker::ONLINE : EstadoWorker::RECOVERING;
}
