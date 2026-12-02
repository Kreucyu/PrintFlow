// =====================================================================================================
// ARQUIVO: Processo.hpp
//
// O QUE É:
//   Um PROCESSO do usuário que quer imprimir arquivos (ex.: o Word mandando imprimir). Cada processo é uma
//   THREAD que percorre uma lista de pedidos: espera o intervalo de cada pedido e envia o arquivo ao spool.
//
// CONCEITOS DE SO:
//   [SO: PRODUTOR-CONSUMIDOR] o processo é o PRODUTOR: coloca trabalhos na fila do Spooler.
//   [SO: THREAD]              cada processo é uma std::thread. (No PrintFlow os "processos" são threads do
//                             mesmo programa e compartilham memória; processos reais teriam memória separada.)
//   [SO: SPOOLING]            o processo entrega o arquivo e segue em frente, sem esperar a impressora
//                             (processo I/O-bound liberado pelo spool). Só bloqueia se o spool estiver CHEIO.
//   [SO: MONITOR]             a espera entre pedidos é um wait com tempo limite, que pode ser interrompido
//                             pelo cancelamento (encerramento do sistema).
//   [SO: ATÔMICO]             estado/enviados/rejeitados são lidos pela interface a qualquer momento.
// =====================================================================================================
#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Spooler;
class Relogio;
class Monitoramento;

// [SO: ESTADOS] Estados do processo (simplificados).
enum class EstadoProcesso { CRIADO, EXECUTANDO, ENCERRADO };

inline const char* nomeDoEstado(EstadoProcesso estado) {
    switch (estado) {
        case EstadoProcesso::CRIADO:     return "CRIADO";
        case EstadoProcesso::EXECUTANDO: return "EXECUTANDO";
        case EstadoProcesso::ENCERRADO:  return "ENCERRADO";
    }
    return "?";
}

// Um pedido: "imprimir o arquivo X, com N páginas, depois de esperar T segundos simulados".
struct PedidoDeImpressao {
    std::string arquivo;
    int paginas = 1;
    double intervaloAntes = 0.0;
};

// Fotografia (cópia) do processo para as telas.
struct FotoProcesso {
    int id = 0;
    std::string nome;
    EstadoProcesso estado = EstadoProcesso::CRIADO;
    int pedidos = 0;      // quantos pedidos ele tem
    int enviados = 0;     // quantos o spool aceitou
    int rejeitados = 0;   // quantos o spool recusou (cheio por tempo demais, ou encerramento)
};

class Processo {
public:
    Processo(int id, std::string nome, std::vector<PedidoDeImpressao> pedidos,
             Spooler& spooler, const Relogio& relogio, Monitoramento& monitor);
    ~Processo();

    // Não pode ser copiado (tem thread e mutex).
    Processo(const Processo&) = delete;
    Processo& operator=(const Processo&) = delete;

    void iniciar();            // [SO: THREAD] cria a thread
    void cancelar();           // pede para parar de enviar (encerramento)
    void aguardarTermino();    // [SO: JOIN]
    FotoProcesso foto() const;

private:
    void executar();                                  // o corpo da thread
    bool esperarIntervalo(double segundosSimulados);  // dorme entre pedidos (ou acorda se cancelado)

    const int idProcesso;
    const std::string nomeProcesso;
    const std::vector<PedidoDeImpressao> pedidos;
    Spooler& spooler;
    const Relogio& relogio;
    Monitoramento& monitor;

    // [SO: ATÔMICO] Só a thread do processo escreve; a interface lê a qualquer momento, sem trava.
    // [C++] std::atomic<int> ≈ AtomicInteger (Java) / int alterado com Interlocked (C#).
    std::atomic<EstadoProcesso> estado{EstadoProcesso::CRIADO};
    std::atomic<int> enviados{0};
    std::atomic<int> rejeitados{0};

    // [SO: MONITOR] mutex + cv + flag "cancelado" para acordar a thread durante a espera entre pedidos.
    std::mutex mutex;
    std::condition_variable cv;
    bool cancelado = false;
    std::thread thread;
};
