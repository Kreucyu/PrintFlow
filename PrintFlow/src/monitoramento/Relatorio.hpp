#pragma once
// =============================================================================
// Relatorio — as fórmulas de tempo exigidas pelo checkpoint.
//
// Para cada trabalho CONCLUÍDO (tempos em segundos simulados):
//   espera  = soma dos períodos em que ficou PRONTO na fila
//             (sem interrupção, é exatamente: início - chegada)
//   retorno = fim - chegada                      (turnaround)
//
// Para o conjunto de trabalhos:
//   espera média  = soma das esperas  / quantidade
//   retorno médio = soma dos retornos / quantidade
//   tempo total   = (maior fim) - (menor chegada)
//                   No exemplo do checkpoint todos chegam em t = 0, então o
//                   tempo total é simplesmente o instante em que o último termina.
//
// Esta função é PURA: recebe uma lista e devolve números. É usada pelo
// painel, pelo relatório final, pela exportação de métricas e pelos testes
// (inclusive a SimulacaoDeterministica).
// =============================================================================
#include <algorithm>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"

struct ResumoDeTempos {
    int quantidade = 0;
    double esperaMedia = 0.0;
    double retornoMedio = 0.0;
    double tempoTotal = 0.0;
};

inline ResumoDeTempos calcularResumo(const std::vector<TrabalhoImpressao>& concluidos) {
    ResumoDeTempos resumo;
    if (concluidos.empty()) return resumo;

    double somaEspera = 0.0;
    double somaRetorno = 0.0;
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
