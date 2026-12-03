#pragma once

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
    double ultimoHeartbeat = 0.0;
    bool falhaSimulada = false;
    std::vector<std::shared_ptr<Impressora>> impressoras;
};

struct FotoWorker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    bool falhaSimulada = false;
    double atrasoDoHeartbeat = 0.0;
    double capacidade = 0.0;
    int trabalhosAtivos = 0;
    std::vector<FotoImpressora> impressoras;
};
