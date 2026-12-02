#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "modelos/Worker.hpp"

class Relogio;
class Spooler;
class Monitoramento;

struct ImpressorasLivres {
    std::unique_lock<std::mutex> trava;
    std::vector<Impressora*> lista;
};

struct SaudeDoWorker {
    int id = 0;
    EstadoWorker estado = EstadoWorker::ONLINE;
    double atraso = 0.0;
};

class GerenciadorImpressoras {
public:
    GerenciadorImpressoras(const Relogio& relogio, Spooler& spooler, Monitoramento& monitor);
    ~GerenciadorImpressoras();

    int adicionarWorker(const std::string& nome);
    bool removerWorker(int idWorker);
    bool simularFalhaDoWorker(int idWorker);
    bool recuperarWorker(int idWorker);

    int adicionarImpressora(const std::string& nome, double velocidade, int idWorker);
    bool removerImpressora(int idImpressora, bool graciosa);
    bool falharImpressora(int idImpressora);
    bool repararImpressora(int idImpressora);

    ImpressorasLivres aguardarImpressorasLivres();

    std::vector<SaudeDoWorker> coletarHeartbeats();
    void mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado, const std::string& motivo);

    std::vector<FotoWorker> foto() const;
    void encerrar();

private:
    int criarWorker(const std::string& nome);
    Worker* buscarWorker(int idWorker);
    std::shared_ptr<Impressora> buscarImpressora(int idImpressora);
    std::vector<Impressora*> listarLivres() const;
    void avisarQueImpressoraFicouLivre();
    void esperarSaida(const std::vector<std::shared_ptr<Impressora>>& impressoras);

    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;

    mutable std::mutex mutexRegistro;
    std::condition_variable cvImpressoraLivre;
    std::vector<Worker> workers;
    std::vector<std::shared_ptr<Impressora>> saindo;
    int proximoIdWorker = 1;
    int proximoIdImpressora = 1;
    bool encerrando = false;
};
