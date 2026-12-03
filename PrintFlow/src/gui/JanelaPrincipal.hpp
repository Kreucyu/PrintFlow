#pragma once

#include <vector>

#include <QMainWindow>

#include "gui/Historico.hpp"
#include "gui/PonteNucleo.hpp"

class Pagina;
class PaginaDashboard;
class PaginaDLQ;
class PaginaEventos;
class PaginaImpressoras;
class PaginaSpool;
class PaginaTestes;
class PaginaTrabalhos;
class PaginaWorkers;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;

class JanelaPrincipal : public QMainWindow {
    Q_OBJECT
public:
    JanelaPrincipal(PonteNucleo& ponte, QWidget* pai = nullptr);

    void irParaPagina(int indice);
    int quantidadeDePaginas() const;
    PaginaDashboard* dashboard() const { return paginaDashboard; }
    PaginaImpressoras* impressoras() const { return paginaImpressoras; }
    PaginaWorkers* workers() const { return paginaWorkers; }
    PaginaSpool* spool() const { return paginaSpool; }
    PaginaTrabalhos* trabalhos() const { return paginaTrabalhos; }
    PaginaDLQ* dlq() const { return paginaDLQ; }
    PaginaEventos* eventos() const { return paginaEventos; }
    PaginaTestes* testes() const { return paginaTestes; }
    bool indicadorDeComandoVisivel() const;
    QString textoDoIndicadorDeComando() const;
    QString ultimaMensagemDeStatus() const;
    const Historico& historicoDaGui() const { return historico; }

protected:
    void closeEvent(QCloseEvent* evento) override;
    void resizeEvent(QResizeEvent* evento) override;

private:
    QWidget* criarBarraLateral();
    QWidget* criarBarraSuperior();
    void receberPacote(PacotePtr pacote);
    void atualizarBarraSuperior();
    void atualizarMenu();
    void mostrarAtividade(int pendentes, const QString& emExecucao);
    void mostrarResultado(const QString& descricao, bool ok, const QString& mensagem);
    void pedirNovaSimulacao();
    void pedirEncerramento();
    void pedirDemonstracao();

    PonteNucleo& ponte;
    Historico historico;
    PacotePtr ultimo;
    bool fechando = false;

    QListWidget* navegacao;
    QStackedWidget* paginas;
    std::vector<Pagina*> listaDePaginas;
    std::vector<QString> nomesDasPaginas;
    PaginaDashboard* paginaDashboard;
    PaginaImpressoras* paginaImpressoras;
    PaginaWorkers* paginaWorkers;
    PaginaSpool* paginaSpool;
    PaginaTrabalhos* paginaTrabalhos;
    PaginaDLQ* paginaDLQ;
    PaginaEventos* paginaEventos;
    PaginaTestes* paginaTestes;

    QLabel* tituloDaPaginaAtual;
    QLabel* estadoDaSimulacao;
    QLabel* infoDaSimulacao;
    QWidget* indicadorDeComando;
    QProgressBar* barraOcupada;
    QLabel* textoDoComando;
    QPushButton* botaoDemo;
    QPushButton* botaoNovaSimulacao;
    QPushButton* botaoEncerrar;
    QLabel* saudeNoMenu;
    QLabel* mensagemDeStatus;
    QWidget* sobreposicao;
};
