// =====================================================================================================
// ARQUIVO: JanelaPrincipal.hpp
//
// O QUE É: a janela da GUI. À esquerda, o menu com as 8 páginas; em cima, a barra com o estado da
// simulação e os botões (Demo, Nova simulação, Encerrar); no meio, a página escolhida.
//
// CONCEITOS DE SO:
//   [SO: THREAD] a janela vive na thread da GUI e NUNCA chama o núcleo diretamente.
//   [SO: TROCA DE MENSAGENS] ela recebe pacotes (fotos) e respostas pela PonteNucleo, e envia pedidos
//   pela PonteNucleo. Ao fechar, pede o encerramento ordenado e espera a resposta "finalizacaoConcluida".
// =====================================================================================================
#pragma once

#include <vector>

#include <QMainWindow>

#include "gui/Historico.hpp"
#include "gui/PonteNucleo.hpp"

// Declarações antecipadas: aqui só usamos ponteiros para estas classes.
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

    // Os métodos públicos abaixo existem principalmente para o Autoteste conseguir navegar e conferir a tela.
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
    // [C++] "override" de métodos do Qt chamados quando o usuário fecha ou redimensiona a janela
    //       (≈ sobrescrever um tratador de evento no Swing/JavaFX ou no WinForms).
    void closeEvent(QCloseEvent* evento) override;
    void resizeEvent(QResizeEvent* evento) override;

private:
    QWidget* criarBarraLateral();
    QWidget* criarBarraSuperior();
    void receberPacote(PacotePtr pacote);   // chega uma foto nova (a cada ~250 ms)
    void atualizarBarraSuperior();
    void atualizarMenu();
    void mostrarAtividade(int pendentes, const QString& emExecucao);
    void mostrarResultado(const QString& descricao, bool ok, const QString& mensagem);
    void pedirNovaSimulacao();
    void pedirEncerramento();
    void pedirDemonstracao();

    PonteNucleo& ponte;    // [C++] referência: a ponte é criada no main_gui.cpp e vive mais que a janela
    Historico historico;
    PacotePtr ultimo;      // o último pacote recebido (para redesenhar ao trocar de página)
    bool fechando = false;

    // [C++] Ponteiros "crus" para widgets: quem apaga é o Qt (cada widget é apagado junto com o pai).
    QListWidget* navegacao;
    QStackedWidget* paginas;              // mostra uma página por vez (≈ CardLayout do Swing)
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
    QWidget* indicadorDeComando;   // "Executando: ..." enquanto o Executor trabalha
    QProgressBar* barraOcupada;
    QLabel* textoDoComando;
    QPushButton* botaoDemo;
    QPushButton* botaoNovaSimulacao;
    QPushButton* botaoEncerrar;
    QLabel* saudeNoMenu;
    QLabel* mensagemDeStatus;
    QWidget* sobreposicao;         // a tela "Encerrando o PrintFlow..." que cobre a janela ao fechar
};
