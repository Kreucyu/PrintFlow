#pragma once
// =============================================================================
// SimulacaoDeterministica — calcula, SEM THREADS, o que o escalonador faria.
//
// Para que serve? Para validar as REGRAS e as FÓRMULAS com números exatos.
// A versão com threads usa um relógio real (acelerado), então o sistema
// operacional sempre introduz atrasos de alguns milissegundos (ele decide
// quando cada thread acorda). Por isso, com threads, os tempos ficam
// "quase" iguais aos do checkpoint. Aqui, o relógio é só uma variável e
// salta de evento em evento (simulação de eventos discretos), então o
// resultado é sempre o mesmo, até a última casa decimal.
//
// IMPORTANTE: usa as MESMAS funções de decisão do sistema real:
//   Escalonador::escolherTrabalho   (FIFO / SJF experimental)
//   Escalonador::escolherImpressora (a mais rápida livre)
//   calcularResumo                  (espera média, retorno médio, tempo total)
// Se alguém mudar uma regra no Escalonador, este teste percebe.
//
// Limite: não simula falhas nem remoções (essas são testadas com threads).
// =============================================================================
#include <string>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "monitoramento/Relatorio.hpp"
#include "nucleo/Configuracao.hpp"

struct EntradaDeTrabalho {
    std::string arquivo;
    int paginas = 1;
    double chegada = 0.0;  // segundos simulados
};

struct ImpressoraSimulada {
    std::string nome;
    double velocidade = 1.0;  // páginas por segundo
};

struct ResultadoDaSimulacao {
    std::vector<TrabalhoImpressao> trabalhos;  // na ordem de DESPACHO
    ResumoDeTempos resumo;
};

ResultadoDaSimulacao simularDeterministico(const std::vector<EntradaDeTrabalho>& entradas,
                                           const std::vector<ImpressoraSimulada>& impressoras,
                                           PoliticaEscalonamento politica);
