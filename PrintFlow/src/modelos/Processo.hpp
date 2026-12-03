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

enum class EstadoProcesso { CRIADO, EXECUTANDO, ENCERRADO };

inline const char* nomeDoEstado(EstadoProcesso estado) {
    switch (estado) {
        case EstadoProcesso::CRIADO:     return "CRIADO";
        case EstadoProcesso::EXECUTANDO: return "EXECUTANDO";
        case EstadoProcesso::ENCERRADO:  return "ENCERRADO";
    }
    return "?";
}

struct PedidoDeImpressao {
    std::string arquivo;
    int paginas = 1;
    double intervaloAntes = 0.0;
};

struct FotoProcesso {
    int id = 0;
    std::string nome;
    EstadoProcesso estado = EstadoProcesso::CRIADO;
    int pedidos = 0;
    int enviados = 0;
    int rejeitados = 0;
};

class Processo {
public:
    Processo(int id, std::string nome, std::vector<PedidoDeImpressao> pedidos,
             Spooler& spooler, const Relogio& relogio, Monitoramento& monitor);
    ~Processo();

    Processo(const Processo&) = delete;
    Processo& operator=(const Processo&) = delete;

    void iniciar();
    void cancelar();
    void aguardarTermino();
    FotoProcesso foto() const;

private:
    void executar();
    bool esperarIntervalo(double segundosSimulados);

    const int idProcesso;
    const std::string nomeProcesso;
    const std::vector<PedidoDeImpressao> pedidos;
    Spooler& spooler;
    const Relogio& relogio;
    Monitoramento& monitor;

    std::atomic<EstadoProcesso> estado{EstadoProcesso::CRIADO};
    std::atomic<int> enviados{0};
    std::atomic<int> rejeitados{0};

    std::mutex mutex;
    std::condition_variable cv;
    bool cancelado = false;
    std::thread thread;
};
