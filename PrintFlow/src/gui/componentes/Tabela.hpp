#pragma once
// =============================================================================
// Tabela — tabela reutilizada por todas as páginas (impressoras, fila, DLQ...).
//
// Cada página monta uma lista de LinhaDaTabela a partir do pacote (cópias) e
// chama atualizar(). A tabela:
//   * mantém a linha selecionada e a posição da rolagem entre atualizações
//     (a "chave" identifica a linha: id da impressora, do trabalho...);
//   * permite ordenar clicando no cabeçalho e filtrar (filtro definido pela página);
//   * mostra uma mensagem quando está vazia.
//
// Peças (padrão Modelo/Visão do Qt):
//   ModeloTabela   : guarda as linhas (os dados)
//   FiltroDaTabela : decide quais linhas aparecem e em que ordem
//   QTableView     : desenha
// =============================================================================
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
    QVariant ordenacao;  // valor para ordenar (ex.: número); vazio = usa o texto
    QColor cor;          // cor do texto (inválida = cor padrão)
    bool negrito = false;
    Qt::Alignment alinhamento = Qt::AlignLeft | Qt::AlignVCenter;
};

struct LinhaDaTabela {
    QString chave;  // identifica a linha (para manter a seleção)
    std::vector<Celula> celulas;
};

// Atalhos para montar células.
Celula celulaTexto(const QString& valor, const QColor& cor = QColor(), bool negrito = false);
Celula celulaNumero(double valor, const QString& textoFormatado, const QColor& cor = QColor());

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
    void definirLarguraDaColuna(int coluna, int largura);
    // A coluna que ocupa o espaço que sobrar (ex.: "Arquivo", "Mensagem").
    void definirColunaElastica(int coluna);

    QString chaveSelecionada() const;
    void selecionar(const QString& chave);
    int quantidadeDeLinhas() const;  // linhas visíveis (depois do filtro)
    QTableView* visao() const { return tabela; }

signals:
    void selecaoMudou(QString chave);
    void linhaAtivada(QString chave);  // duplo clique

protected:
    bool eventFilter(QObject* objeto, QEvent* evento) override;

private:
    void verificarSelecao();
    void atualizarMensagemVazia();

    ModeloTabela* modelo;
    FiltroDaTabela* filtro;
    QTableView* tabela;
    QLabel* mensagemVazia;
    QString ultimaChave;
};
