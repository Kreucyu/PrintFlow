// =====================================================================================================
// ARQUIVO: Worker.hpp
//
// O QUE É:
//   Um WORKER representa uma "máquina" que hospeda impressoras (como um servidor de impressão numa rede).
//   Ele manda HEARTBEATS ("estou vivo"). Se os heartbeats param, o sistema desconfia que o worker caiu.
//   Tudo é SIMULADO dentro do mesmo programa: não existe rede nem outra máquina de verdade.
//
// CONCEITOS DE SO:
//   [SO: TOLERÂNCIA A FALHAS] detecção de falha por TIMEOUT de heartbeat:
//       ONLINE -> DEGRADED (atrasou) -> OFFLINE (atrasou demais) -> RECOVERING -> ONLINE (voltou estável).
//   Analogia com sistemas distribuídos (a arquitetura só imita essa organização).
// =====================================================================================================
#pragma once

#include <memory>   // std::shared_ptr (ponteiro com contagem de referências)
#include <string>
#include <vector>

#include "modelos/Impressora.hpp"

// [SO: ESTADOS] Estados de um worker.
//   ONLINE     = respondendo; suas impressoras recebem trabalho
//   DEGRADED   = heartbeat atrasado; não recebe trabalho NOVO, mas termina o que está fazendo
//   OFFLINE    = considerado morto; os trabalhos em andamento voltam para a fila
//   RECOVERING = voltou a responder; precisa de alguns heartbeats seguidos para ser ONLINE de novo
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

// O worker em si. Só é lido/alterado com a trava do registro (GerenciadorImpressoras::mutexRegistro).
struct Worker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    double ultimoHeartbeat = 0.0;    // instante (simulado) do último "estou vivo"
    bool falhaSimulada = false;      // true = o usuário mandou "simular falha": o worker para de responder
    // As impressoras deste worker.
    // [C++] std::shared_ptr<Impressora> ≈ uma referência do Java/C# com contagem: o objeto só é destruído
    //       quando a ÚLTIMA cópia do ponteiro deixa de existir. Isso permite que quem está removendo uma
    //       impressora continue com ela "viva" até a thread dela terminar, mesmo depois de tirá-la da lista.
    std::vector<std::shared_ptr<Impressora>> impressoras;
};

// Fotografia (cópia) de um worker para telas e métricas.
struct FotoWorker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    bool falhaSimulada = false;
    double atrasoDoHeartbeat = 0.0;   // há quanto tempo não manda heartbeat
    double capacidade = 0.0;          // soma das velocidades das impressoras (pág/s)
    int trabalhosAtivos = 0;          // quantas impressoras dele estão com trabalho
    std::vector<FotoImpressora> impressoras;
};
