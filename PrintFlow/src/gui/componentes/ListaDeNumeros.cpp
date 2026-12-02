// =====================================================================================================
// ARQUIVO: ListaDeNumeros.cpp
//
// O QUE É: monta a grade da ListaDeNumeros. Cada item ocupa 3 colunas da grade (nome, valor, detalhe);
// os itens descem primeiro pela coluna e depois passam para a próxima (como num jornal).
// =====================================================================================================
#include "gui/componentes/ListaDeNumeros.hpp"

#include <QGridLayout>
#include <QLabel>

#include "gui/Tema.hpp"

ListaDeNumeros::ListaDeNumeros(const QStringList& nomes, int colunas, QWidget* pai) : QWidget(pai) {
    auto* grade = new QGridLayout(this);
    grade->setContentsMargins(0, 0, 0, 0);
    grade->setHorizontalSpacing(12);
    grade->setVerticalSpacing(6);

    // Divisão arredondando para cima: 7 itens em 2 colunas = 4 linhas.
    const int linhas = (static_cast<int>(nomes.size()) + colunas - 1) / colunas;
    for (int i = 0; i < nomes.size(); i++) {
        const int linha = i % linhas;
        const int coluna = (i / linhas) * 3;
        auto* nome = new QLabel(nomes[i], this);
        nome->setObjectName("TextoFraco");
        auto* valor = new QLabel("—", this);
        valor->setObjectName("TextoForte");
        valor->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto* detalhe = new QLabel(this);
        detalhe->setObjectName("TextoFraco");
        detalhe->setWordWrap(true);
        grade->addWidget(nome, linha, coluna);
        grade->addWidget(valor, linha, coluna + 1);
        grade->addWidget(detalhe, linha, coluna + 2);
        valores.push_back(valor);
        detalhes.push_back(detalhe);
    }
    for (int c = 0; c < colunas; c++) grade->setColumnStretch(c * 3 + 2, 1);
}

void ListaDeNumeros::definir(int indice, const QString& valor, const QString& detalhe, const QColor& corDeAtencao) {
    const auto i = static_cast<size_t>(indice);
    valores[i]->setText(valor);
    detalhes[i]->setText(detalhe);
    tema::colorirTexto(valores[i], corDeAtencao);
}

QString ListaDeNumeros::valor(int indice) const {
    return valores[static_cast<size_t>(indice)]->text();
}
