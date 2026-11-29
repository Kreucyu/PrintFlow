#pragma once
// =============================================================================
// VerificadorDeSaude — o "health check" dos workers (heartbeat).
//
// Uma thread que, a cada 'intervaloHeartbeat' (segundos simulados):
//   1. SIMULA o envio do heartbeat: todo worker sem falha simulada "responde"
//      e seu ultimoHeartbeat vira "agora". Um worker com falha fica calado.
//      (Num sistema real o worker mandaria isso pela rede; aqui é simulado.)
//   2. Calcula o ATRASO = agora - ultimoHeartbeat.
//   3. Decide o novo estado com a máquina de estados abaixo.
//
//   ONLINE ──atraso > limiteDegradado──> DEGRADED ──atraso > timeoutOffline──> OFFLINE
//     ^                                     │                                    │
//     └──────── atraso normal ──────────────┘                     voltou a responder
//     ^                                                                          v
//     └──── N heartbeats seguidos ──── RECOVERING <──────────────────────────────┘
//                                          │ parou de responder de novo
//                                          └──────────────> OFFLINE
//
// Por que não declarar OFFLINE no primeiro atraso? Um atraso isolado pode ser
// só lentidão momentânea. Exigir que o atraso passe de um TIMEOUT evita
// "alarmes falsos" (e o estado DEGRADED mostra o problema antes disso).
//
// Este verificador só DECIDE. Quem EXECUTA as consequências (interromper
// trabalhos, reparar impressoras) é o GerenciadorImpressoras.
// =============================================================================
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

#include "nucleo/Configuracao.hpp"

class Relogio;
class GerenciadorImpressoras;

class VerificadorDeSaude {
public:
    VerificadorDeSaude(const Configuracao& config, const Relogio& relogio, GerenciadorImpressoras& gerenciador);
    ~VerificadorDeSaude();

    void iniciar();
    void encerrar();  // acorda a thread e espera ela terminar

private:
    void executar();        // corpo da thread
    void verificarUmaVez();

    const Configuracao& config;
    const Relogio& relogio;
    GerenciadorImpressoras& gerenciador;

    // Usado só para dormir entre verificações de forma interrompível.
    std::mutex mutex;
    std::condition_variable cv;
    bool parar = false;

    // Heartbeats seguidos de cada worker em RECOVERING.
    // Só a thread do verificador usa este mapa, então não precisa de trava.
    std::map<int, int> heartbeatsSeguidos;

    std::thread thread;
};
