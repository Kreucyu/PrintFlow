#pragma once

#include <deque>
#include <functional>
#include <map>
#include <utility>
#include <vector>

#include "gui/TiposDaPonte.hpp"

struct Amostra {
    double tempo = 0.0;
    double concluidos = 0.0;
    double throughputMedio = 0.0;
    double taxaRecente = 0.0;
    double fila = 0.0;
    double pendentes = 0.0;
    double utilizacaoMedia = 0.0;
};

class Historico {
public:
    void registrar(const PacoteDeEstado& pacote);

    int idSimulacao() const { return simulacao; }
    const std::deque<Amostra>& amostras() const { return listaDeAmostras; }
    const std::deque<Evento>& eventos() const { return listaDeEventos; }
    long long eventosPerdidos() const { return perdidos; }
    long long eventosDescartados() const { return descartados; }

    std::vector<Evento> eventosRecentes(size_t quantidade, const std::function<bool(const Evento&)>& condicao) const;
    std::vector<Evento> eventosDoTrabalho(int idTrabalho) const;
    std::deque<std::pair<double, double>> utilizacaoDaImpressora(int idImpressora) const;

    static constexpr size_t MAXIMO_DE_AMOSTRAS = 720;
    static constexpr size_t MAXIMO_DE_EVENTOS = 5000;

private:
    int simulacao = 0;
    std::deque<Amostra> listaDeAmostras;
    std::deque<Evento> listaDeEventos;
    long long perdidos = 0;
    long long descartados = 0;
    std::map<int, std::deque<std::pair<double, double>>> utilizacoes;
};
