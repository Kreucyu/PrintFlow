#pragma once
// =============================================================================
// Historico — memória CURTA da GUI para desenhar gráficos e listas de eventos.
//
// O núcleo só informa o estado ATUAL (cada pacote é uma foto). Para desenhar
// "concluídos ao longo do tempo", a GUI guarda as fotos anteriores como
// amostras. NÃO é uma segunda implementação de métricas: cada amostra é só uma
// cópia de valores que já vieram prontos do núcleo (calcularMetricas).
//
// A única conta feita aqui é a "taxa recente" do gráfico de throughput:
// (concluídos agora − concluídos há 10 s simulados) ÷ 10 s, usando dois
// valores reais do contador de concluídos.
//
// Vive e é usado só na thread da GUI (não precisa de trava).
// =============================================================================
#include <deque>
#include <map>
#include <string>

#include "gui/TiposDaPonte.hpp"

struct Amostra {
    double tempo = 0.0;            // segundos simulados
    double concluidos = 0.0;
    double throughputMedio = 0.0;  // métrica do núcleo (trabalhos/min)
    double taxaRecente = 0.0;      // trabalhos/min nos últimos 10 s simulados
    double fila = 0.0;
    double pendentes = 0.0;
    double utilizacaoMedia = 0.0;
};

class Historico {
public:
    // Registra um pacote. Se for de outra simulação, começa do zero.
    void registrar(const PacoteDeEstado& pacote);

    int idSimulacao() const { return simulacao; }
    const std::deque<Amostra>& amostras() const { return listaDeAmostras; }
    const std::deque<Evento>& eventos() const { return listaDeEventos; }
    // Descartados pelo núcleo antes de chegarem à GUI.
    long long eventosPerdidos() const { return perdidos; }
    // Descartados pela própria GUI: pelo Coletor ou por passar de MAXIMO_DE_EVENTOS aqui.
    long long eventosDescartados() const { return descartados; }
    // Utilização de cada impressora ao longo do tempo (chave: id da impressora).
    const std::deque<std::pair<double, double>>* utilizacaoDaImpressora(int idImpressora) const;

    static constexpr size_t MAXIMO_DE_AMOSTRAS = 720;  // ~3 min de tela com coleta a cada 250 ms
    static constexpr size_t MAXIMO_DE_EVENTOS = 5000;

private:
    int simulacao = 0;
    std::deque<Amostra> listaDeAmostras;
    std::deque<Evento> listaDeEventos;
    long long perdidos = 0;
    long long descartados = 0;
    std::map<int, std::deque<std::pair<double, double>>> utilizacoes;
};
