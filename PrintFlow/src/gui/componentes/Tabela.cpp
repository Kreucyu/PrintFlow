#include "gui/componentes/Tabela.hpp"

#include <QEvent>
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QScrollBar>
#include <QTableView>
#include <QVBoxLayout>

#include "gui/Tema.hpp"

Celula celulaTexto(const QString& valor, const QColor& cor, bool negrito) {
    Celula celula;
    celula.texto = valor;
    celula.cor = cor;
    celula.negrito = negrito;
    return celula;
}

Celula celulaNumero(double valor, const QString& textoFormatado, const QColor& cor) {
    Celula celula;
    celula.texto = textoFormatado;
    celula.ordenacao = valor;
    celula.cor = cor;
    celula.alinhamento = Qt::AlignRight | Qt::AlignVCenter;
    return celula;
}

// =============================================================================
// ModeloTabela
// =============================================================================
ModeloTabela::ModeloTabela(const QStringList& c, QObject* pai) : QAbstractTableModel(pai), cabecalhos(c) {}

void ModeloTabela::atualizar(std::vector<LinhaDaTabela> novas) {
    bool mesmasLinhas = novas.size() == linhas.size();
    for (size_t i = 0; mesmasLinhas && i < novas.size(); i++) mesmasLinhas = novas[i].chave == linhas[i].chave;

    if (mesmasLinhas) {
        // Mesmas linhas, valores novos: avisa que os dados mudaram (a seleção é mantida).
        linhas = std::move(novas);
        if (!linhas.empty()) emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
    } else {
        // Linhas entraram ou saíram: recomeça o modelo (a Tabela restaura a seleção).
        beginResetModel();
        linhas = std::move(novas);
        endResetModel();
    }
}

int ModeloTabela::linhaDaChave(const QString& chave) const {
    for (size_t i = 0; i < linhas.size(); i++) {
        if (linhas[i].chave == chave) return static_cast<int>(i);
    }
    return -1;
}

int ModeloTabela::rowCount(const QModelIndex& pai) const {
    return pai.isValid() ? 0 : static_cast<int>(linhas.size());
}

int ModeloTabela::columnCount(const QModelIndex& pai) const {
    return pai.isValid() ? 0 : static_cast<int>(cabecalhos.size());
}

QVariant ModeloTabela::data(const QModelIndex& indice, int papel) const {
    if (!indice.isValid()) return {};
    const LinhaDaTabela& linha = linhas[static_cast<size_t>(indice.row())];
    if (indice.column() >= static_cast<int>(linha.celulas.size())) return {};
    const Celula& celula = linha.celulas[static_cast<size_t>(indice.column())];
    switch (papel) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole:
            return celula.texto;
        case Qt::UserRole:  // usado para ordenar
            return celula.ordenacao.isValid() ? celula.ordenacao : QVariant(celula.texto);
        case Qt::ForegroundRole:
            return celula.cor.isValid() ? QVariant(celula.cor) : QVariant();
        case Qt::TextAlignmentRole:
            return QVariant(static_cast<int>(celula.alinhamento));
        case Qt::FontRole:
            if (celula.negrito) {
                QFont fonte;
                fonte.setBold(true);
                return fonte;
            }
            return {};
        default:
            return {};
    }
}

QVariant ModeloTabela::headerData(int secao, Qt::Orientation orientacao, int papel) const {
    if (orientacao != Qt::Horizontal || secao >= cabecalhos.size()) return {};
    if (papel == Qt::DisplayRole) return cabecalhos[secao];
    if (papel == Qt::TextAlignmentRole) {
        // O cabeçalho segue o alinhamento do conteúdo (números à direita, textos à esquerda).
        Qt::Alignment alinhamento = Qt::AlignLeft | Qt::AlignVCenter;
        if (!linhas.empty() && secao < static_cast<int>(linhas.front().celulas.size())) {
            alinhamento = linhas.front().celulas[static_cast<size_t>(secao)].alinhamento;
        }
        return QVariant(static_cast<int>(alinhamento));
    }
    return {};
}

// =============================================================================
// FiltroDaTabela
// =============================================================================
void FiltroDaTabela::definirPredicado(std::function<bool(const LinhaDaTabela&)> novo) {
    predicado = std::move(novo);
    invalidate();
}

bool FiltroDaTabela::filterAcceptsRow(int linhaDeOrigem, const QModelIndex&) const {
    if (!predicado) return true;
    const auto* modelo = static_cast<const ModeloTabela*>(sourceModel());
    return predicado(modelo->linha(linhaDeOrigem));
}

// =============================================================================
// Tabela
// =============================================================================
Tabela::Tabela(const QStringList& cabecalhos, QWidget* pai) : QWidget(pai) {
    modelo = new ModeloTabela(cabecalhos, this);
    filtro = new FiltroDaTabela(this);
    filtro->setSourceModel(modelo);

    tabela = new QTableView(this);
    tabela->setModel(filtro);
    tabela->setAlternatingRowColors(true);
    tabela->setSelectionBehavior(QAbstractItemView::SelectRows);
    tabela->setSelectionMode(QAbstractItemView::SingleSelection);
    tabela->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tabela->setShowGrid(false);
    tabela->setWordWrap(false);
    tabela->verticalHeader()->setVisible(false);
    tabela->verticalHeader()->setDefaultSectionSize(30);
    tabela->horizontalHeader()->setStretchLastSection(true);
    tabela->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    tabela->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    tabela->horizontalHeader()->setHighlightSections(false);
    permitirOrdenacao(true);

    mensagemVazia = new QLabel(tabela->viewport());
    mensagemVazia->setAlignment(Qt::AlignCenter);
    mensagemVazia->setObjectName("TextoFraco");
    mensagemVazia->setText("nada para mostrar");
    tabela->viewport()->installEventFilter(this);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(tabela);

    connect(tabela->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { verificarSelecao(); });
    connect(tabela, &QTableView::doubleClicked, this, [this](const QModelIndex& indice) {
        int linha = filtro->mapToSource(indice).row();
        if (linha >= 0) emit linhaAtivada(modelo->linha(linha).chave);
    });
}

void Tabela::atualizar(std::vector<LinhaDaTabela> linhas) {
    // Guarda a seleção e a rolagem: o usuário não deve "perder o lugar"
    // só porque chegou uma foto nova.
    const QString selecionada = chaveSelecionada();
    const int rolagem = tabela->verticalScrollBar()->value();
    {
        const QSignalBlocker bloqueio(tabela->selectionModel());  // evita avisos falsos de "seleção mudou"
        modelo->atualizar(std::move(linhas));
        if (!selecionada.isEmpty()) selecionar(selecionada);
    }
    tabela->verticalScrollBar()->setValue(rolagem);
    atualizarMensagemVazia();
    verificarSelecao();
}

void Tabela::definirFiltro(std::function<bool(const LinhaDaTabela&)> predicado) {
    filtro->definirPredicado(std::move(predicado));
    atualizarMensagemVazia();
    verificarSelecao();
}

void Tabela::reaplicarFiltro() {
    filtro->reaplicar();
    atualizarMensagemVazia();
    verificarSelecao();
}

void Tabela::permitirOrdenacao(bool permitir) {
    tabela->setSortingEnabled(permitir);
    if (permitir) tabela->sortByColumn(-1, Qt::AscendingOrder);  // começa na ordem do núcleo
}

void Tabela::definirMensagemVazia(const QString& mensagem) {
    mensagemVazia->setText(mensagem);
}

void Tabela::definirLarguraDaColuna(int coluna, int largura) {
    tabela->setColumnWidth(coluna, largura);
}

void Tabela::definirColunaElastica(int coluna) {
    tabela->horizontalHeader()->setStretchLastSection(false);
    tabela->horizontalHeader()->setSectionResizeMode(coluna, QHeaderView::Stretch);
}

QString Tabela::chaveSelecionada() const {
    const QModelIndexList selecionadas = tabela->selectionModel()->selectedRows();
    if (selecionadas.isEmpty()) return {};
    int linha = filtro->mapToSource(selecionadas.first()).row();
    return linha >= 0 ? modelo->linha(linha).chave : QString();
}

void Tabela::selecionar(const QString& chave) {
    int linha = modelo->linhaDaChave(chave);
    if (linha < 0) {
        tabela->clearSelection();
        return;
    }
    QModelIndex indice = filtro->mapFromSource(modelo->index(linha, 0));
    if (indice.isValid()) {
        tabela->selectionModel()->select(indice, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        tabela->selectionModel()->setCurrentIndex(indice, QItemSelectionModel::NoUpdate);
    }
}

int Tabela::quantidadeDeLinhas() const {
    return filtro->rowCount();
}

bool Tabela::eventFilter(QObject* objeto, QEvent* evento) {
    if (objeto == tabela->viewport() && evento->type() == QEvent::Resize) {
        mensagemVazia->setGeometry(tabela->viewport()->rect());
    }
    return QWidget::eventFilter(objeto, evento);
}

void Tabela::verificarSelecao() {
    QString atual = chaveSelecionada();
    if (atual != ultimaChave) {
        ultimaChave = atual;
        emit selecaoMudou(atual);
    }
}

void Tabela::atualizarMensagemVazia() {
    mensagemVazia->setGeometry(tabela->viewport()->rect());
    mensagemVazia->setVisible(filtro->rowCount() == 0);
}
