#include "gui/componentes/CartaoMetrica.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include "gui/Tema.hpp"

CartaoMetrica::CartaoMetrica(const QString& titulo, QWidget* pai) : QFrame(pai) {
    setObjectName("Cartao");
    setMinimumHeight(92);

    faixa = new QFrame(this);
    faixa->setFixedWidth(3);

    auto* rotuloTitulo = new QLabel(titulo.toUpper(), this);
    rotuloTitulo->setObjectName("TituloDoCartao");
    rotuloValor = new QLabel("—", this);
    rotuloValor->setObjectName("ValorDoCartao");
    rotuloDetalhe = new QLabel(QString(), this);
    rotuloDetalhe->setObjectName("DetalheDoCartao");

    auto* textos = new QVBoxLayout();
    textos->setContentsMargins(12, 10, 12, 10);
    textos->setSpacing(2);
    textos->addWidget(rotuloTitulo);
    textos->addWidget(rotuloValor);
    textos->addWidget(rotuloDetalhe);
    textos->addStretch();

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(0);
    layout->addWidget(faixa);
    layout->addLayout(textos, 1);

    definir("—");
}

void CartaoMetrica::definir(const QString& valor, const QString& detalhe, const QColor& corDeDestaque) {
    rotuloValor->setText(valor);
    rotuloDetalhe->setText(detalhe);
    QColor cor = corDeDestaque.isValid() ? corDeDestaque : tema::AZUL;
    if (cor != corAtual) {  // só troca o estilo quando a cor muda (evita redesenho à toa)
        corAtual = cor;
        faixa->setStyleSheet(QString("background-color: %1; border-radius: 1px;").arg(cor.name()));
    }
}

QString CartaoMetrica::valor() const {
    return rotuloValor->text();
}
