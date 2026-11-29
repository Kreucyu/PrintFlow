#pragma once
// =============================================================================
// Worker — um "nó de trabalho" SIMULADO que hospeda uma ou mais impressoras.
//
// Inspiração: em sistemas distribuídos (RabbitMQ, Kubernetes...), consumidores
// rodam em máquinas diferentes e podem cair. Aqui tudo roda em UMA máquina:
// o Worker é só um agrupamento de impressoras com um estado de saúde.
//
// Estados (decididos pelo VerificadorDeSaude a partir do heartbeat):
//   ONLINE     : respondendo normalmente; recebe trabalhos novos.
//   DEGRADED   : heartbeat atrasado, mas ainda dentro do timeout. Termina o
//                que está fazendo, mas NÃO recebe trabalhos novos.
//   OFFLINE    : passou do timeout. Os trabalhos das impressoras dele são
//                interrompidos e voltam para a fila (contam como falha).
//   RECOVERING : voltou a responder depois de OFFLINE; precisa de alguns
//                heartbeats seguidos para provar que está estável.
//
// Este struct é só DADO. Quem mantém a coerência (e protege com mutex) é o
// GerenciadorImpressoras: ninguém mexe num Worker sem a trava do registro.
// =============================================================================
#include <memory>
#include <string>
#include <vector>

#include "modelos/Impressora.hpp"

enum class EstadoWorker { ONLINE, DEGRADED, OFFLINE, RECOVERING };

inline const char* nomeDoEstado(EstadoWorker estado) {
    switch (estado) {
        case EstadoWorker::ONLINE:     return "ONLINE";
        case EstadoWorker::DEGRADED:   return "DEGRADED";
        case EstadoWorker::OFFLINE:    return "OFFLINE";
        case EstadoWorker::RECOVERING: return "RECOVERING";
    }
    return "?";
}

struct Worker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    double ultimoHeartbeat = 0.0;  // segundos simulados
    bool falhaSimulada = false;    // true = "a máquina caiu" (para de mandar heartbeat)

    // O worker é DONO das suas impressoras (unique_ptr: dono único).
    std::vector<std::unique_ptr<Impressora>> impressoras;

    // Só workers ONLINE recebem trabalhos novos.
    bool recebeTrabalhos() const { return estado == EstadoWorker::ONLINE; }

    // Capacidade de processamento = soma das velocidades (páginas por segundo).
    double capacidade() const {
        double total = 0.0;
        for (const auto& impressora : impressoras) total += impressora->velocidade();
        return total;
    }
};

// Cópia para a interface/métricas.
struct FotoWorker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    bool falhaSimulada = false;
    double atrasoDoHeartbeat = 0.0;  // há quanto tempo não manda heartbeat
    double capacidade = 0.0;
    int trabalhosAtivos = 0;
    std::vector<FotoImpressora> impressoras;
};
