#pragma once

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
