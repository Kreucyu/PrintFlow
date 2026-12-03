#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <QMetaType>
#include <QString>

#include "monitoramento/Metricas.hpp"
#include "nucleo/PrintFlow.hpp"

struct Simulacao {
    Simulacao(int numero, const Configuracao& config) : id(numero), sistema(config) {}

    const int id;
    PrintFlow sistema;
    std::atomic<bool> encerrada{false};
};
using SimulacaoPtr = std::shared_ptr<Simulacao>;
using SimulacaoFraca = std::weak_ptr<Simulacao>;

struct PacoteDeEstado {
    int idSimulacao = 0;
    bool simulacaoEncerrada = false;
    Configuracao configuracao;
    FotoSistema foto;
    Metricas metricas;
    std::vector<Evento> eventosNovos;
    long long eventosPerdidos = 0;
    long long eventosDescartados = 0;
};
using PacotePtr = std::shared_ptr<const PacoteDeEstado>;

struct ResultadoComando {
    bool ok = true;
    QString mensagem;

    static ResultadoComando sucesso(const QString& texto = QString()) { return {true, texto}; }
    static ResultadoComando falha(const QString& texto) { return {false, texto}; }
};

using AcaoDeComando = std::function<ResultadoComando(PrintFlow&)>;

Q_DECLARE_METATYPE(SimulacaoPtr)
Q_DECLARE_METATYPE(SimulacaoFraca)
Q_DECLARE_METATYPE(PacotePtr)

inline void registrarTiposDaPonte() {
    qRegisterMetaType<SimulacaoPtr>("SimulacaoPtr");
    qRegisterMetaType<SimulacaoFraca>("SimulacaoFraca");
    qRegisterMetaType<PacotePtr>("PacotePtr");
}
