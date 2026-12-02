#include "gui/componentes/CartaoMetrica.hpp"

#include <QLabel>
#include <QVBoxLayout>

#include "gui/Tema.hpp"

CartaoMetrica::CartaoMetrica(const QString& titulo, QWidget* pai) : QWidget(pai) {
    auto* rotuloTitulo = new QLabel(titulo, this);
    rotuloTitulo->setObjectName("TextoFraco");
    rotuloValor = new QLabel("—", this);
    rotuloValor->setObjectName("ValorDoCartao");
    rotuloDetalhe = new QLabel(this);
    rotuloDetalhe->setObjectName("TextoFraco");
    rotuloDetalhe->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(rotuloTitulo);
    layout->addWidget(rotuloValor);
    layout->addWidget(rotuloDetalhe);
}

void CartaoMetrica::definir(const QString& valor, const QString& detalhe, const QColor& corDeAtencao) {
    rotuloValor->setText(valor);
    rotuloDetalhe->setText(detalhe);
    tema::colorirTexto(rotuloValor, corDeAtencao);
}

QString CartaoMetrica::valor() const {
    return rotuloValor->text();
}
