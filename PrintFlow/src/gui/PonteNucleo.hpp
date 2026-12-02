// =====================================================================================================
// ARQUIVO: PonteNucleo.hpp
//
// O QUE É: a "ponte" entre a janela (GUI) e o núcleo PrintFlow. A janela só fala com a PonteNucleo.
// A Ponte cria e gerencia DUAS threads extras e um objeto em cada uma:
//
//   thread da janela (principal) : JanelaPrincipal + PonteNucleo
//   thread "PrintFlow-Executor"  : Executor  -> executa os comandos no núcleo, um por vez
//   thread "PrintFlow-Coletor"   : Coletor   -> tira uma foto do núcleo a cada 250 ms
//
// E dentro do núcleo ainda existem as threads dele (escalonador, workers, processos, verificador...).
//
// CONCEITOS DE SO:
//   [SO: THREAD]             criação (start) e término (quit + wait = join) das duas threads da GUI.
//   [SO: TROCA DE MENSAGENS] tudo entre as threads é mensagem (sinal/slot ou invokeMethod enfileirado).
//   [SO: BACKPRESSURE]       guiOcupada: a única variável compartilhada, atômica, que segura o Coletor.
//   [SO: ESCALONAMENTO]      os comandos formam uma fila FIFO (descricoesPendentes) atendida pelo Executor.
// =====================================================================================================
#pragma once

#include <atomic>
#include <deque>        // std::deque = fila de duas pontas (≈ ArrayDeque do Java / LinkedList do C#)
#include <functional>
#include <vector>

#include <QObject>
#include <QString>
#include <QThread>      // QThread ≈ Thread do Java/C#, mas com um LAÇO DE EVENTOS (fila de mensagens)

#include "gui/TiposDaPonte.hpp"

class Coletor;
class Executor;

class PonteNucleo : public QObject {
    Q_OBJECT
public:
    // [C++] "explicit" impede conversões automáticas; "QObject* pai = nullptr" é parâmetro com valor padrão.
    explicit PonteNucleo(QObject* pai = nullptr);
    // [C++] "~PonteNucleo()" é o DESTRUTOR (roda quando o objeto morre). "override" ≈ @Override.
    ~PonteNucleo() override;

    // Cria as threads e a primeira simulação.
    void iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs = 250);

    // Pedidos da janela. Cada um vira uma MENSAGEM para o Executor e devolve o número do pedido.
    int enviarComando(const QString& descricao, AcaoDeComando acao);
    int novaSimulacao(const Configuracao& configuracao, bool montarDemonstracao);
    int encerrarSimulacao();
    void finalizar();   // começa o encerramento ordenado (ao fechar a janela)

    int comandosPendentes() const { return static_cast<int>(descricoesPendentes.size()); }
    bool estaFinalizada() const { return finalizada; }
    const std::vector<SimulacaoFraca>& simulacoesCriadas() const { return criadas; }

// Mensagens que a Ponte repassa para a janela.
signals:
    void estadoAtualizado(PacotePtr pacote);                                       // nova foto
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);  // resposta
    void atividadeMudou(int pendentes, QString emExecucao);                        // "1 comando na fila..."
    void finalizacaoConcluida();                                                   // pode fechar

private:
    int enfileirar(const QString& descricao, std::function<void(int)> tarefa);
    void avisarAtividade();
    void receberPacote(PacotePtr pacote);
    void aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem);
    void encerrarThreads();

    QThread threadColetor;
    QThread threadExecutor;
    Coletor* coletor = nullptr;      // vive na threadColetor
    Executor* executor = nullptr;    // vive na threadExecutor
    // [SO: ATÔMICO] / [SO: BACKPRESSURE] true = "a janela ainda está desenhando o último pacote".
    // O Coletor põe true ao enviar; a Ponte põe false depois que a janela desenhou.
    std::atomic<bool> guiOcupada{false};

    // Os campos abaixo só são usados pela thread da janela, então não precisam de trava.
    int proximoIdComando = 1;
    std::deque<QString> descricoesPendentes;   // fila FIFO dos pedidos que ainda não tiveram resposta
    bool iniciada = false;
    bool finalizando = false;
    bool finalizada = false;
    std::vector<SimulacaoFraca> criadas;       // todas as simulações já criadas (referências fracas)
};
