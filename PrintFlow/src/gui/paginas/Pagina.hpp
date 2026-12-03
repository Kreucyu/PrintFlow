#pragma once

#include <functional>
#include <initializer_list>
#include <vector>

#include <QStringList>
#include <QWidget>

#include "gui/Historico.hpp"
#include "gui/PonteNucleo.hpp"

class CartaoMetrica;
class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSplitter;
class QVBoxLayout;
class Tabela;

class Pagina : public QWidget {
    Q_OBJECT
public:
    Pagina(PonteNucleo& ponte, QWidget* pai = nullptr) : QWidget(pai), ponte(ponte) {}

    void receber(const PacotePtr& pacote, const Historico& novoHistorico) {
        ultimo = pacote;
        historico = &novoHistorico;
        atualizar(*pacote);
    }

protected:
    virtual void atualizar(const PacoteDeEstado& pacote) = 0;

    int pedir(const QString& descricao, AcaoDeComando acao) { return ponte.enviarComando(descricao, std::move(acao)); }
    int pedir(const QString& descricao, const QString& sucesso, const QString& falha,
              std::function<bool(PrintFlow&)> acao);
    void aoClicar(QPushButton* botao, Tabela* tabela, std::function<void(int)> acao);
    bool simulacaoAtiva() const { return ultimo && !ultimo->simulacaoEncerrada; }

    static QPushButton* criarBotao(const QString& texto, const QString& tipo, QWidget* pai);
    static QLabel* criarTituloDeSecao(const QString& texto, QWidget* pai);
    static QLabel* criarTextoFraco(const QString& texto, QWidget* pai);
    static QHBoxLayout* criarBarra(std::initializer_list<QPushButton*> botoes);
    static QFrame* criarPainel(QWidget* pai);
    static QFrame* criarPainelDeCartoes(const QStringList& titulos, std::vector<CartaoMetrica*>& cartoes, QWidget* pai);
    static QSplitter* criarDivisor(Qt::Orientation orientacao, QWidget* principal, QWidget* secundario);
    QVBoxLayout* criarLayout();

    PonteNucleo& ponte;
    PacotePtr ultimo;
    const Historico* historico = nullptr;
};
