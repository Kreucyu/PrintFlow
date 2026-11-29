#include "gui/paginas/Pagina.hpp"

#include <QLabel>
#include <QPushButton>

QPushButton* Pagina::criarBotao(const QString& texto, const QString& tipo, QWidget* pai) {
    auto* botao = new QPushButton(texto, pai);
    if (!tipo.isEmpty()) botao->setProperty("tipo", tipo);  // "primario" ou "perigo" (ver Tema.cpp)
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
