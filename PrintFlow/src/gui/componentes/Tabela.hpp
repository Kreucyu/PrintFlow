// =====================================================================================================
// ARQUIVO: Tabela.hpp
//
// O QUE É: a tabela usada em quase todas as páginas (impressoras, workers, trabalhos, DLQ, eventos).
// Segue o padrão MODEL/VIEW do Qt (≈ TableModel + JTable do Swing / DataGrid + ItemsSource do C#):
//
//   ModeloTabela   (os DADOS: lista de linhas)
//        |
//   FiltroDaTabela (um "proxy" no meio: filtra e ordena SEM mexer nos dados)
//        |
//   QTableView     (a VISÃO: desenha na tela)
//
// Cada linha tem uma "chave" (ex.: "J7"). Isso permite manter a MESMA linha selecionada quando os dados
// são trocados a cada pacote, mesmo que a linha mude de posição.
// Só aparência, sem conceito de SO.
// =====================================================================================================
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

// Uma célula: o texto mostrado, o valor usado para ORDENAR (ex.: o número 12, não o texto "12 s"),
// cor, negrito e alinhamento. QVariant ≈ "Object": guarda um valor de qualquer tipo.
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

// Atalhos para criar células de texto, de número com texto formatado e de inteiro.
Celula celulaTexto(const QString& valor, const QColor& cor = QColor(), bool negrito = false);
Celula celulaNumero(double valor, const QString& textoFormatado, const QColor& cor = QColor());
Celula celulaInteiro(long long valor, const QColor& cor = QColor());

// O MODELO: guarda as linhas e responde às perguntas da visão ("quantas linhas?", "o que vai na
// célula (3, 2)?"). Os quatro métodos com "override" são os que o Qt exige (≈ implementar uma interface).
class ModeloTabela : public QAbstractTableModel {
    Q_OBJECT
public:
    ModeloTabela(const QStringList& cabecalhos, QObject* pai);
    void atualizar(std::vector<LinhaDaTabela> novas);   // troca todas as linhas de uma vez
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

// O FILTRO: só deixa passar as linhas que o "predicado" aprovar (≈ stream().filter(...) / Where(...)).
// Também ordena pelo valor de Qt::UserRole (o campo "ordenacao" da célula).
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

// O componente que as páginas usam: junta modelo + filtro + visão, a mensagem "tabela vazia" e a
// lógica de manter a seleção pela chave.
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
    void selecaoMudou(QString chave);   // o usuário selecionou outra linha
    void linhaAtivada(QString chave);   // duplo clique na linha

protected:
    // Intercepta eventos da visão (ex.: redimensionar) para recalcular a largura da coluna elástica.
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
