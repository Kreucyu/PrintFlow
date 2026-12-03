#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "modelos/TrabalhoImpressao.hpp"

class Relogio;
class Spooler;
class Monitoramento;

enum class EstadoImpressora { DISPONIVEL, IMPRIMINDO, COM_FALHA, ENCERRANDO };

inline const char* nomeDoEstado(EstadoImpressora estado) {
    switch (estado) {
        case EstadoImpressora::DISPONIVEL: return "DISPONIVEL";
        case EstadoImpressora::IMPRIMINDO: return "IMPRIMINDO";
        case EstadoImpressora::COM_FALHA:  return "COM_FALHA";
        case EstadoImpressora::ENCERRANDO: return "ENCERRANDO";
    }
    return "?";
}

struct FotoImpressora {
    int id = 0;
    std::string nome;
    double velocidade = 0.0;
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    bool comunicacaoOk = true;
    std::optional<TrabalhoImpressao> trabalho;
    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double utilizacao = 0.0;
};

class Impressora {
public:
    Impressora(int id, std::string nome, double paginasPorSegundo, int idWorker,
               const Relogio& relogio, Spooler& spooler, Monitoramento& monitor,
               std::function<void()> avisarQueFicouLivre);
    ~Impressora();

    Impressora(const Impressora&) = delete;
    Impressora& operator=(const Impressora&) = delete;

    void iniciar();
    void aguardarTermino();

    void atribuirTrabalho(TrabalhoImpressao trabalho);
    void solicitarEncerramento(MotivoInterrupcao motivo);
    void registrarFalha(MotivoInterrupcao motivo);
    bool reparar();
    void definirComunicacao(bool ok);

    bool estaDisponivel() const;
    FotoImpressora foto() const;

    int id() const { return idImpressora; }
    int idWorker() const { return idDoWorker; }
    const std::string& nome() const { return nomeImpressora; }
    double velocidade() const { return paginasPorSegundo; }

private:
    void executar();
    void imprimirPaginas(std::unique_lock<std::mutex>& trava);
    void entregarTrabalho(std::unique_lock<std::mutex>& trava);
    void interromper(MotivoInterrupcao motivo);

    const int idImpressora;
    const std::string nomeImpressora;
    const double paginasPorSegundo;
    const int idDoWorker;
    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;
    const std::function<void()> avisarQueFicouLivre;
    const double criadaEm;

    mutable std::mutex mutex;
    std::condition_variable cv;
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    std::optional<TrabalhoImpressao> trabalhoAtual;
    MotivoInterrupcao pedidoDeInterrupcao = MotivoInterrupcao::NENHUM;
    bool comunicacaoOk = true;

    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double tempoOcupado = 0.0;
    double inicioDoTrabalhoAtual = 0.0;

    std::mutex mutexDoJoin;
    std::thread thread;
};
