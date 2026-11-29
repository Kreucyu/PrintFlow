#pragma once
// =============================================================================
// Processo — um CLIENTE que manda arquivos para imprimir (o PRODUTOR).
//
// Cada processo é uma thread (exigência do checkpoint). Ele:
//   1. é criado com uma lista de pedidos (arquivo + páginas);
//   2. para cada pedido, chama spooler.enviarTrabalho(...);
//   3. NÃO espera a impressão: assim que o spool aceita, segue em frente.
//      Essa é a essência do spooling: o processo não fica preso à
//      impressora lenta;
//   4. termina quando acabam os pedidos.
//
// O processo só conhece o Spooler. Ele não sabe quais impressoras existem
// (modelo cliente-servidor: o Spooler é o servidor).
//
// Observação: este "processo" é uma THREAD que representa um processo do
// usuário. Não criamos processos reais do sistema operacional.
// =============================================================================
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

// Um arquivo que o processo quer imprimir.
struct PedidoDeImpressao {
    std::string arquivo;
    int paginas = 1;
    double intervaloAntes = 0.0;  // segundos simulados que o processo "trabalha" antes de enviar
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

    void iniciar();          // cria a thread
    void cancelar();         // pede para parar (usado no encerramento)
    void aguardarTermino();  // join
    FotoProcesso foto() const;

private:
    void executar();  // corpo da thread

    const int idProcesso;
    const std::string nomeProcesso;
    const std::vector<PedidoDeImpressao> pedidos;
    Spooler& spooler;
    const Relogio& relogio;
    Monitoramento& monitor;

    mutable std::mutex mutex;     // protege os campos abaixo
    std::condition_variable cv;   // permite "acordar" o processo no cancelamento
    EstadoProcesso estado = EstadoProcesso::CRIADO;
    bool cancelado = false;
    int enviados = 0;
    int rejeitados = 0;

    std::thread thread;
};
