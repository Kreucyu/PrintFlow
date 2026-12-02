#pragma once

#include <functional>
#include <vector>

#include <QAbstractTableModel>
#include <QColor>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariant>
#include <QWidget>

class QLabel;
class QTableView;

struct Celula {
    QString texto;
    QVariant ordenacao;
    QColor cor;
    bool negrito = false;
    Qt::Alignment alinhamento = Qt::AlignLeft | Qt::AlignVCenter;
};

struct LinhaDaTabela {
    QString chave;
    std::vector<Celula> celulas;
};

Celula celulaTexto(const QString& valor, const QColor& cor = QColor(), bool negrito = false);
Celula celulaNumero(double valor, const QString& textoFormatado, const QColor& cor = QColor());
Celula celulaInteiro(long long valor, const QColor& cor = QColor());

class ModeloTabela : public QAbstractTableModel {
    Q_OBJECT
public:
    ModeloTabela(const QStringList& cabecalhos, QObject* pai);
    void atualizar(std::vector<LinhaDaTabela> novas);
    const LinhaDaTabela& linha(int indice) const { return linhas[static_cast<size_t>(indice)]; }
    int linhaDaChave(const QString& chave) const;

    int rowCount(const QModelIndex& pai = QModelIndex()) const override;
    int columnCount(const QModelIndex& pai = QModelIndex()) const override;
    QVariant data(const QModelIndex& indice, int papel) const override;
    QVariant headerData(int secao, Qt::Orientation orientacao, int papel) const override;

private:
    QStringList cabecalhos;
    std::vector<LinhaDaTabela> linhas;
};

class FiltroDaTabela : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit FiltroDaTabela(QObject* pai) : QSortFilterProxyModel(pai) { setSortRole(Qt::UserRole); }
    void definirPredicado(std::function<bool(const LinhaDaTabela&)> novo);
    void reaplicar() { invalidate(); }

protected:
    bool filterAcceptsRow(int linhaDeOrigem, const QModelIndex& pai) const override;

private:
    std::function<bool(const LinhaDaTabela&)> predicado;
};

class Tabela : public QWidget {
    Q_OBJECT
public:
    explicit Tabela(const QStringList& cabecalhos, QWidget* pai = nullptr);

    void atualizar(std::vector<LinhaDaTabela> linhas);
    void definirFiltro(std::function<bool(const LinhaDaTabela&)> predicado);
    void reaplicarFiltro();
    void permitirOrdenacao(bool permitir);
    void definirMensagemVazia(const QString& mensagem);
    void definirColunas(const std::vector<int>& larguras, int colunaElastica);

    QString chaveSelecionada() const;
    void selecionar(const QString& chave);
    int quantidadeDeLinhas() const;
    QTableView* visao() const { return tabela; }

signals:
    void selecaoMudou(QString chave);
    void linhaAtivada(QString chave);

protected:
    bool eventFilter(QObject* objeto, QEvent* evento) override;

private:
    void verificarSelecao();
    void atualizarMensagemVazia();
    void ajustarColunaElastica();

    ModeloTabela* modelo;
    FiltroDaTabela* filtro;
    QTableView* tabela;
    QLabel* mensagemVazia;
    QString ultimaChave;
    int elastica = -1;
    int larguraElastica = 0;
    int larguraTotal = 0;
};
