// =====================================================================================================
// ARQUIVO: Pagina.cpp
//
// O QUE É: as funções de apoio da classe-base Pagina (ver Pagina.hpp): pedir comandos, ligar botões e
// criar peças visuais padronizadas.
// =====================================================================================================
#include "gui/paginas/Pagina.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/Tabela.hpp"

// Embrulha uma ação "bool" numa ação que devolve ResultadoComando e envia pela ponte.
// [SO: TROCA DE MENSAGENS] a lambda leva CÓPIAS (sucesso, falha, acao) porque vai rodar mais tarde, em
// outra thread (Executor), depois que esta função já terminou.
int Pagina::pedir(const QString& descricao, const QString& sucesso, const QString& falha,
                  std::function<bool(PrintFlow&)> acao) {
    return pedir(descricao, [sucesso, falha, acao = std::move(acao)](PrintFlow& sistema) {
        return acao(sistema) ? ResultadoComando::sucesso(sucesso) : ResultadoComando::falha(falha);
    });
}

// No clique, pega a chave da linha selecionada (que é o id do item) e chama a ação com esse id.
void Pagina::aoClicar(QPushButton* botao, Tabela* tabela, std::function<void(int)> acao) {
    connect(botao, &QPushButton::clicked, this, [tabela, acao = std::move(acao)] {
        const int id = tabela->chaveSelecionada().toInt();
        if (id > 0) acao(id);
    });
}

QPushButton* Pagina::criarBotao(const QString& texto, const QString& tipo, QWidget* pai) {
    auto* botao = new QPushButton(texto, pai);
    if (!tipo.isEmpty()) botao->setProperty("tipo", tipo);
    botao->setCursor(Qt::PointingHandCursor);
    return botao;
}

QLabel* Pagina::criarTituloDeSecao(const QString& texto, QWidget* pai) {
    auto* rotulo = new QLabel(texto, pai);
    rotulo->setObjectName("TituloDeSecao");
    return rotulo;
}

QLabel* Pagina::criarTextoFraco(const QString& texto, QWidget* pai) {
    auto* rotulo = new QLabel(texto, pai);
    rotulo->setObjectName("TextoFraco");
    rotulo->setWordWrap(true);
    return rotulo;
}

QHBoxLayout* Pagina::criarBarra(std::initializer_list<QPushButton*> botoes) {
    auto* barra = new QHBoxLayout();
    barra->setSpacing(8);
    for (QPushButton* botao : botoes) barra->addWidget(botao);
    return barra;
}

QFrame* Pagina::criarPainel(QWidget* pai) {
    auto* painel = new QFrame(pai);
    painel->setObjectName("Painel");
    return painel;
}

QFrame* Pagina::criarPainelDeCartoes(const QStringList& titulos, std::vector<CartaoMetrica*>& cartoes, QWidget* pai) {
    auto* painel = criarPainel(pai);
    auto* layout = new QHBoxLayout(painel);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(20);
    for (const QString& titulo : titulos) {
        cartoes.push_back(new CartaoMetrica(titulo, painel));
        layout->addWidget(cartoes.back(), 1);
    }
    return painel;
}

QSplitter* Pagina::criarDivisor(Qt::Orientation orientacao, QWidget* principal, QWidget* secundario) {
    auto* divisor = new QSplitter(orientacao);
    divisor->addWidget(principal);
    divisor->addWidget(secundario);
    divisor->setStretchFactor(0, 3);
    divisor->setStretchFactor(1, 1);
    divisor->setChildrenCollapsible(false);
    return divisor;
}

QVBoxLayout* Pagina::criarLayout() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    return layout;
}
