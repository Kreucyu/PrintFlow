// =====================================================================================================
// ARQUIVO: Historico.hpp
//
// O QUE É: a "memória" da janela. Cada pacote que chega do Coletor é só uma foto do momento; o Historico
// guarda as fotos anteriores em forma de AMOSTRAS (para os gráficos ao longo do tempo) e a lista de
// eventos (para a página de Eventos e os detalhes de cada trabalho).
//
// Só a thread da janela usa o Historico, então ele não precisa de nenhuma trava.
//
// CONCEITOS DE SO:
//   [SO: OBSERVABILIDADE] séries de throughput, fila e utilização para os gráficos.
//   Os buffers são LIMITADOS (720 amostras, 5000 eventos): quando enchem, o mais antigo sai. É um
//   buffer circular, a mesma ideia do log de eventos do Monitoramento.
// =====================================================================================================
#pragma once

#include <deque>
#include <functional>
#include <map>        // std::map = dicionário ordenado (≈ TreeMap do Java / SortedDictionary do C#)
#include <utility>    // std::pair = um par de valores (≈ Map.Entry / Tuple<A,B>)
#include <vector>

#include "gui/TiposDaPonte.hpp"

// Um ponto dos gráficos: os números do sistema num instante "tempo" (em segundos simulados).
struct Amostra {
    double tempo = 0.0;
    double concluidos = 0.0;
    double throughputMedio = 0.0;    // trabalhos por minuto desde o início
    double taxaRecente = 0.0;        // trabalhos por minuto nos últimos ~10 s
    double fila = 0.0;
    double pendentes = 0.0;
    double utilizacaoMedia = 0.0;
};

class Historico {
public:
    // Recebe um pacote novo e atualiza as listas. Chamado pela janela a cada pacote.
    void registrar(const PacoteDeEstado& pacote);

    int idSimulacao() const { return simulacao; }
    const std::deque<Amostra>& amostras() const { return listaDeAmostras; }
    const std::deque<Evento>& eventos() const { return listaDeEventos; }
    long long eventosPerdidos() const { return perdidos; }
    long long eventosDescartados() const { return descartados; }

    // Os N eventos mais recentes que passam no filtro "condicao" (≈ Predicate<Evento> / Func<Evento,bool>).
    std::vector<Evento> eventosRecentes(size_t quantidade, const std::function<bool(const Evento&)>& condicao) const;
    std::vector<Evento> eventosDoTrabalho(int idTrabalho) const;
    // Série (tempo, utilização) de uma impressora, para o mini-gráfico do painel de detalhes.
    std::deque<std::pair<double, double>> utilizacaoDaImpressora(int idImpressora) const;

    static constexpr size_t MAXIMO_DE_AMOSTRAS = 720;
    static constexpr size_t MAXIMO_DE_EVENTOS = 5000;

private:
    int simulacao = 0;
    std::deque<Amostra> listaDeAmostras;
    std::deque<Evento> listaDeEventos;
    long long perdidos = 0;
    long long descartados = 0;
    // id da impressora -> série (tempo, utilização)
    std::map<int, std::deque<std::pair<double, double>>> utilizacoes;
};
