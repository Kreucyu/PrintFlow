#pragma once

#include <atomic>
#include <vector>

#include <QObject>

#include "gui/TiposDaPonte.hpp"

class QTimer;

class Coletor : public QObject {
    Q_OBJECT
public:
    Coletor(int intervaloMs, std::atomic<bool>& guiOcupada);

    static constexpr size_t MAXIMO_DE_EVENTOS_ACUMULADOS = 5000;

public slots:
    void iniciar();
    void definirSimulacao(SimulacaoPtr nova);
    void parar();

signals:
    void estadoAtualizado(PacotePtr pacote);
    void parado();

private:
    void coletar();

    const int intervaloMs;
    std::atomic<bool>& guiOcupada;
    QTimer* timer = nullptr;
    SimulacaoPtr simulacao;
    long long ultimaSequencia = 0;
    std::vector<Evento> eventosAcumulados;
    long long perdidosAcumulados = 0;
    long long descartadosAcumulados = 0;
};
