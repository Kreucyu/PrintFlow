// =====================================================================================================
// ARQUIVO: Relatorio.hpp
//
// O QUE É: calcula as médias de tempo dos trabalhos CONCLUÍDOS (o "relatório" do checkpoint).
//
// CONCEITOS DE SO: [SO: ESCALONAMENTO] métricas clássicas de escalonamento:
//   espera média  = média do tempo que cada trabalho passou na fila (estado PRONTO)
//   retorno médio = média de (fim - chegada) de cada trabalho  (turnaround)
//   tempo total   = do primeiro trabalho que chegou até o último que terminou
// =====================================================================================================
#pragma once

#include <algorithm>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"

struct ResumoDeTempos {
    int quantidade = 0;        // quantos trabalhos entraram na conta
    double esperaMedia = 0.0;
    double retornoMedio = 0.0;
    double tempoTotal = 0.0;
};

inline ResumoDeTempos calcularResumo(const std::vector<TrabalhoImpressao>& concluidos) {
    ResumoDeTempos resumo;
    if (concluidos.empty()) return resumo;   // nada concluído: tudo zero

    double somaEspera = 0.0;
    double somaRetorno = 0.0;
    // [C++] .front() = o primeiro elemento da lista.
    double menorChegada = concluidos.front().chegada;
    double maiorFim = concluidos.front().fim;
    for (const TrabalhoImpressao& trabalho : concluidos) {
        somaEspera += trabalho.tempoDeEspera();
        somaRetorno += trabalho.tempoDeRetorno();
        menorChegada = std::min(menorChegada, trabalho.chegada);
        maiorFim = std::max(maiorFim, trabalho.fim);
    }
    resumo.quantidade = static_cast<int>(concluidos.size());
    resumo.esperaMedia = somaEspera / resumo.quantidade;
    resumo.retornoMedio = somaRetorno / resumo.quantidade;
    resumo.tempoTotal = maiorFim - menorChegada;
    return resumo;
}
