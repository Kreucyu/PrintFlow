// =====================================================================================================
// ARQUIVO: Executor.hpp
//
// O QUE É: o objeto que vive na thread "PrintFlow-Executor". É o ÚNICO que executa comandos no
// PrintFlow (adicionar impressora, criar processo, falhar worker, encerrar...). A janela só pede.
//
// POR QUE UMA THREAD SÓ PARA ISSO? Alguns comandos podem demorar (ex.: encerrar espera as threads do
// núcleo terminarem com join). Se rodassem na thread da janela, a tela travaria. Aqui, a janela manda a
// mensagem e continua respondendo; quando o comando termina, o Executor manda a resposta de volta.
//
// CONCEITOS DE SO:
//   [SO: THREAD]             uma thread dedicada a executar comandos.
//   [SO: TROCA DE MENSAGENS] pedido chega como mensagem; resposta volta como sinal (comandoConcluido).
//   [SO: ESCALONAMENTO]      os comandos são atendidos em ordem de chegada (FIFO), UM POR VEZ, porque a
//                             fila de eventos da thread é FIFO e a thread é única. Isso também evita que
//                             dois comandos da GUI mexam no núcleo ao mesmo tempo (exclusão mútua "de
//                             graça", sem mutex).
// =====================================================================================================
#pragma once

#include <functional>

#include <QObject>
#include <QString>

#include "gui/TiposDaPonte.hpp"

class Executor : public QObject {
    Q_OBJECT
public:
    // Todos estes métodos são chamados por MENSAGEM (QueuedConnection), então rodam na thread Executor.
    // "idComando" é o número do pedido, devolvido na resposta para a janela saber qual pedido terminou.
    void executar(int idComando, const QString& descricao, const AcaoDeComando& acao);
    void novaSimulacao(int idComando, const QString& descricao, const Configuracao& config, bool montarDemo);
    void encerrarSimulacao(int idComando, const QString& descricao);
    void finalizar();   // usado ao fechar o programa

signals:
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);  // resposta
    void simulacaoTrocada(SimulacaoPtr nova);    // para o Coletor passar a observar a simulação nova
    void simulacaoCriada(SimulacaoFraca nova);   // para a Ponte guardar a lista (usada pelo Autoteste)
    void finalizado();

private:
    // Roda a ação, captura exceções e SEMPRE manda a resposta (mesmo que dê erro).
    void responder(int idComando, const QString& descricao, const std::function<ResultadoComando()>& acao);
    bool simulacaoRodando() const { return simulacao && !simulacao->encerrada; }
    void encerrarAtual();

    SimulacaoPtr simulacao;        // a simulação atual (só esta thread mexe neste campo)
    int proximoIdSimulacao = 1;
};
