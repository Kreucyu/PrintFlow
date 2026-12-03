#pragma once

#include <functional>

#include <QObject>
#include <QString>

#include "gui/TiposDaPonte.hpp"

class Executor : public QObject {
    Q_OBJECT
public:
    void executar(int idComando, const QString& descricao, const AcaoDeComando& acao);
    void novaSimulacao(int idComando, const QString& descricao, const Configuracao& config, bool montarDemo);
    void encerrarSimulacao(int idComando, const QString& descricao);
    void finalizar();

signals:
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);
    void simulacaoTrocada(SimulacaoPtr nova);
    void simulacaoCriada(SimulacaoFraca nova);
    void finalizado();

private:
    void responder(int idComando, const QString& descricao, const std::function<ResultadoComando()>& acao);
    bool simulacaoRodando() const { return simulacao && !simulacao->encerrada; }
    void encerrarAtual();

    SimulacaoPtr simulacao;
    int proximoIdSimulacao = 1;
};
