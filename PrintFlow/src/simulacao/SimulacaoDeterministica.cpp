#include "simulacao/SimulacaoDeterministica.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <limits>

#include "nucleo/Escalonador.hpp"

ResultadoDaSimulacao simularDeterministico(const std::vector<EntradaDeTrabalho>& entradas,
                                           const std::vector<ImpressoraSimulada>& impressoras,
                                           PoliticaEscalonamento politica) {
    ResultadoDaSimulacao resultado;
    if (impressoras.empty()) return resultado;  // sem impressoras, nada é impresso

    // Os trabalhos, em ordem de chegada (id = posição na lista de entrada).
    std::vector<TrabalhoImpressao> todos;
    for (size_t i = 0; i < entradas.size(); i++) {
        TrabalhoImpressao trabalho;
        trabalho.id = static_cast<int>(i) + 1;
        trabalho.nomeArquivo = entradas[i].arquivo;
        trabalho.totalPaginas = entradas[i].paginas;
        trabalho.paginasRestantes = entradas[i].paginas;
        trabalho.chegada = entradas[i].chegada;
        trabalho.entrouNaFilaEm = entradas[i].chegada;
        todos.push_back(trabalho);
    }
    std::stable_sort(todos.begin(), todos.end(), [](const TrabalhoImpressao& a, const TrabalhoImpressao& b) {
        return a.chegada < b.chegada;
    });

    const double tolerancia = 1e-9;                         // comparação de números reais
    std::vector<double> livreEm(impressoras.size(), 0.0);  // quando cada impressora fica livre
    std::deque<TrabalhoImpressao> fila;
    size_t proximaChegada = 0;
    double tempo = 0.0;

    while (resultado.trabalhos.size() < todos.size()) {
        // 1) Quem já chegou entra na fila (no fim, como no Spooler).
        while (proximaChegada < todos.size() && todos[proximaChegada].chegada <= tempo + tolerancia) {
            fila.push_back(todos[proximaChegada++]);
        }

        // 2) Quais impressoras estão livres neste instante?
        std::vector<OpcaoDeImpressora> livres;
        for (size_t i = 0; i < impressoras.size(); i++) {
            if (livreEm[i] <= tempo + tolerancia) {
                livres.push_back({static_cast<int>(i) + 1, impressoras[i].velocidade});
            }
        }

        // 3) Se há trabalho e impressora livre: despacha com as MESMAS regras do Escalonador.
        if (!fila.empty() && !livres.empty()) {
            size_t qual = static_cast<size_t>(livres[Escalonador::escolherImpressora(livres)].id - 1);
            size_t indice = Escalonador::escolherTrabalho(fila, politica);
            TrabalhoImpressao trabalho = fila[indice];
            fila.erase(fila.begin() + static_cast<std::ptrdiff_t>(indice));

            trabalho.inicio = tempo;
            trabalho.esperaAcumulada = tempo - trabalho.chegada;
            trabalho.fim = tempo + trabalho.totalPaginas / impressoras[qual].velocidade;
            trabalho.paginasRestantes = 0;
            trabalho.estado = EstadoTrabalho::CONCLUIDO;
            trabalho.impressora = impressoras[qual].nome;
            livreEm[qual] = trabalho.fim;
            resultado.trabalhos.push_back(trabalho);
            continue;  // no mesmo instante pode existir outra impressora livre
        }

        // 4) Nada a fazer agora: o relógio SALTA para o próximo evento
        //    (uma impressora ficar livre ou um trabalho chegar).
        double proximoEvento = std::numeric_limits<double>::infinity();
        for (double instante : livreEm) {
            if (instante > tempo + tolerancia) proximoEvento = std::min(proximoEvento, instante);
        }
        if (proximaChegada < todos.size()) proximoEvento = std::min(proximoEvento, todos[proximaChegada].chegada);
        if (proximoEvento == std::numeric_limits<double>::infinity()) break;  // segurança
        tempo = proximoEvento;
    }

    resultado.resumo = calcularResumo(resultado.trabalhos);
    return resultado;
}
