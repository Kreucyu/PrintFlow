#pragma once

#include <atomic>
#include <deque>
#include <functional>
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

    void iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs = 250);

    int enviarComando(const QString& descricao, AcaoDeComando acao);
    int novaSimulacao(const Configuracao& configuracao, bool montarDemonstracao);
    int encerrarSimulacao();
    void finalizar();

    int comandosPendentes() const { return static_cast<int>(descricoesPendentes.size()); }
    bool estaFinalizada() const { return finalizada; }
    const std::vector<SimulacaoFraca>& simulacoesCriadas() const { return criadas; }

signals:
    void estadoAtualizado(PacotePtr pacote);
    void comandoConcluido(int idComando, QString descricao, bool ok, QString mensagem);
    void atividadeMudou(int pendentes, QString emExecucao);
    void finalizacaoConcluida();

private:
    int enfileirar(const QString& descricao, std::function<void(int)> tarefa);
    void avisarAtividade();
    void receberPacote(PacotePtr pacote);
    void aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem);
    void encerrarThreads();

    QThread threadColetor;
    QThread threadExecutor;
    Coletor* coletor = nullptr;
    Executor* executor = nullptr;
    std::atomic<bool> guiOcupada{false};

    int proximoIdComando = 1;
    std::deque<QString> descricoesPendentes;
    bool iniciada = false;
    bool finalizando = false;
    bool finalizada = false;
    std::vector<SimulacaoFraca> criadas;
};
