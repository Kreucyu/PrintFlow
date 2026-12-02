#pragma once

#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

#include "nucleo/Configuracao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"

class Relogio;

class VerificadorDeSaude {
public:
    VerificadorDeSaude(const Configuracao& config, const Relogio& relogio, GerenciadorImpressoras& gerenciador);
    ~VerificadorDeSaude();

    void iniciar();
    void encerrar();

private:
    void executar();
    void verificarUmaVez();
    EstadoWorker proximoEstado(const SaudeDoWorker& worker);

    const Configuracao& config;
    const Relogio& relogio;
    GerenciadorImpressoras& gerenciador;

    std::map<int, int> heartbeatsSeguidos;

    std::mutex mutex;
    std::condition_variable cv;
    bool parar = false;
    std::thread thread;
};
