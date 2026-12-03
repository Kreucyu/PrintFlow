#pragma once

#include <cstddef>
#include <deque>
#include <thread>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "nucleo/Configuracao.hpp"

class Spooler;
class GerenciadorImpressoras;
class Monitoramento;

struct OpcaoDeImpressora {
    int id = 0;
    double velocidade = 0.0;
};

class Escalonador {
public:
    Escalonador(Spooler& spooler, GerenciadorImpressoras& gerenciador, Monitoramento& monitor,
                PoliticaEscalonamento politica);
    ~Escalonador();

    void iniciar();
    void aguardarTermino();

    static size_t escolherTrabalho(const std::deque<TrabalhoImpressao>& fila, PoliticaEscalonamento politica);
    static size_t escolherImpressora(const std::vector<OpcaoDeImpressora>& livres);

private:
    void executar();

    Spooler& spooler;
    GerenciadorImpressoras& gerenciador;
    Monitoramento& monitor;
    const PoliticaEscalonamento politica;
    std::thread thread;
};
