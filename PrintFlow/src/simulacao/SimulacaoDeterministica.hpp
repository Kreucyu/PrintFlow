// =====================================================================================================
// ARQUIVO: SimulacaoDeterministica.hpp
//
// O QUE É:
//   Uma simulação SEM THREADS e SEM RELÓGIO REAL, que aplica as MESMAS regras de escalonamento do sistema
//   de verdade (FIFO + impressora mais rápida livre). Calcula, "no papel", quando cada trabalho começa e
//   termina. Serve para conferir os números EXATOS do checkpoint (cenário 15): o sistema com threads deve
//   dar resultados muito próximos destes.
//
// CONCEITOS DE SO: [SO: ESCALONAMENTO] (simulação de eventos discretos: o tempo pula de evento em evento).
// =====================================================================================================
#pragma once

#include <string>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "monitoramento/Relatorio.hpp"
#include "nucleo/Configuracao.hpp"

// Um trabalho de entrada: arquivo, páginas e instante de chegada.
struct EntradaDeTrabalho {
    std::string arquivo;
    int paginas = 1;
    double chegada = 0.0;
};

// Uma impressora da simulação: nome e velocidade (pág/s).
struct ImpressoraSimulada {
    std::string nome;
    double velocidade = 1.0;
};

// Resultado: cada trabalho com início/fim calculados e o resumo (espera, retorno, tempo total).
struct ResultadoDaSimulacao {
    std::vector<TrabalhoImpressao> trabalhos;
    ResumoDeTempos resumo;
};

ResultadoDaSimulacao simularDeterministico(const std::vector<EntradaDeTrabalho>& entradas,
                                           const std::vector<ImpressoraSimulada>& impressoras,
                                           PoliticaEscalonamento politica);
