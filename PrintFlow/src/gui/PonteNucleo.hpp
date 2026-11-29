#pragma once
// =============================================================================
// PonteNucleo — o ÚNICO ponto de contato entre a GUI e o núcleo do PrintFlow.
//
//   Thread da GUI                 Thread do Coletor            Thread do Executor
//   ─────────────                 ─────────────────            ──────────────────
//   páginas e botões              lê foto() 4x/s     ┐         executa comandos
//        │ enviarComando() ───────────────────────────┼────────> (um por vez)
//        │ <─── estadoAtualizado(pacote) ─────────────┘          │
//        │ <─── comandoIniciado / comandoConcluido ───────────────┘
//
// Garantias para a GUI:
//   * a thread da GUI NUNCA chama o núcleo nem trava um mutex dele: só coloca
//     pedidos na fila do Executor e recebe pacotes prontos;
//   * os comandos são executados na ordem em que foram pedidos;
//   * enquanto um comando demorado roda, as fotos continuam chegando;
//   * finalizar() encerra tudo sem bloquear a tela e avisa no final
//     (sinal finalizacaoConcluida).
// =============================================================================
#include <atomic>
#include <deque>
#include <vector>

#include <QObject>
#include <QString>
#include <QThread>

#include "gui/TiposDaPonte.hpp"

class Coletor;
class Executor;

class PonteNucleo : public QObject {
    Q_OBJECT
public:
    explicit PonteNucleo(QObject* pai = nullptr);
    ~PonteNucleo() override;

    // Cria as threads e a primeira simulação (já rodando, com o worker-1).
    void iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs = 250);

    // ----- Pedidos (todos assíncronos: devolvem o número do comando na hora) ----
    int enviarComando(const QString& descricao, AcaoDeComando acao);
    int novaSimulacao(const Configuracao& configuracao, bool montarDemonstracao);
    int encerrarSimulacao();
    void finalizar();

    // ----- Consultas (só dados da própria GUI; nada do núcleo) -----------------------
    int comandosPendentes() const { return static_cast<int>(descricoesPendentes.size()); }
    // O comando da frente da fila (o que o Executor está executando ou vai executar já).
    QString comandoEmExecucao() const { return descricoesPendentes.empty() ? QString() : descricoesPendentes.front(); }
    bool estaFinalizada() const { return finalizada; }

    // Só para o autoteste: verifica se as simulações antigas foram destruídas.
    // São referências FRACAS: não mantêm nenhuma simulação viva.
    const std::vector<SimulacaoFraca>& simulacoesCriadas() const { return criadas; }

signals:
    void estadoAtualizado(PacotePtr pacote);
    void comandoIniciado(int idComando, QString descricao);
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);
    void atividadeMudou(int pendentes, QString emExecucao);  // para o indicador "executando..."
    void finalizacaoConcluida();

private:
    int registrarPedido(const QString& descricao);
    void avisarAtividade();
    void receberPacote(PacotePtr pacote);
    void aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem);
    void encerrarThreads();

    QThread threadColetor;
    QThread threadExecutor;
    Coletor* coletor = nullptr;
    Executor* executor = nullptr;
    std::atomic<bool> guiOcupada{false};  // backpressure entre Coletor e GUI

    // Estado da própria GUI (só a thread da GUI mexe: dispensa trava).
    // Os comandos terminam na MESMA ordem em que foram pedidos (o Executor é
    // uma fila FIFO), então a frente desta lista é sempre o comando atual.
    int proximoIdComando = 1;
    std::deque<QString> descricoesPendentes;
    bool iniciada = false;
    bool finalizando = false;
    bool finalizada = false;
    std::vector<SimulacaoFraca> criadas;
};
