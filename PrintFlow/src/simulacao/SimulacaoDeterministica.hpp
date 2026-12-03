#pragma once

#include <string>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "monitoramento/Relatorio.hpp"
#include "nucleo/Configuracao.hpp"

struct EntradaDeTrabalho {
    std::string arquivo;
    int paginas = 1;
    double chegada = 0.0;
};

struct ImpressoraSimulada {
    std::string nome;
    double velocidade = 1.0;
};

struct ResultadoDaSimulacao {
    std::vector<TrabalhoImpressao> trabalhos;
    ResumoDeTempos resumo;
};

ResultadoDaSimulacao simularDeterministico(const std::vector<EntradaDeTrabalho>& entradas,
                                           const std::vector<ImpressoraSimulada>& impressoras,
                                           PoliticaEscalonamento politica);
