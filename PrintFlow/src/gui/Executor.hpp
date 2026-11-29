#pragma once
// =============================================================================
// Executor — a thread que EXECUTA os comandos da GUI no núcleo.
//
// Vive na sua própria QThread. Os comandos chegam como mensagens na fila de
// eventos dessa thread (conexões "queued" do Qt) e são executados UM DE CADA
// VEZ, na ordem de chegada: é um produtor-consumidor em que a GUI produz
// pedidos e o Executor consome.
//
// Por que uma thread só para isso? Alguns comandos BLOQUEIAM:
//   removerImpressora(graciosa)  espera o trabalho atual terminar;
//   removerWorker / encerrar      fazem join de threads.
// Rodando aqui, quem espera é o Executor. A tela continua respondendo e o
// Coletor continua mandando fotos (são threads diferentes).
//
// O Executor é o DONO da simulação atual: cria, encerra e troca.
// =============================================================================
#include <QObject>
#include <QString>

#include "gui/TiposDaPonte.hpp"

class Executor : public QObject {
    Q_OBJECT
public:
    Executor() = default;

    // Estes métodos são chamados SEMPRE na thread do Executor
    // (a PonteNucleo os agenda com QMetaObject::invokeMethod + QueuedConnection).
    void executar(int idComando, const QString& descricao, const AcaoDeComando& acao);
    void novaSimulacao(int idComando, const Configuracao& config, bool montarDemo);
    void encerrarSimulacao(int idComando);
    void finalizar();

signals:
    void comandoIniciado(int idComando, QString descricao);
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);
    void simulacaoTrocada(SimulacaoPtr nova);   // para o Coletor (referência forte)
    void simulacaoCriada(SimulacaoFraca nova);  // para a GUI (só referência fraca)
    void finalizado();

private:
    // Encerra a simulação atual (se ainda estiver rodando). Pode demorar
    // alguns milissegundos: faz join de todas as threads do PrintFlow.
    void encerrarAtual();

    SimulacaoPtr simulacao;
    int proximoIdSimulacao = 1;
};
