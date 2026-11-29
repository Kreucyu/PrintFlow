#include "gui/componentes/FaixaDaFila.hpp"

#include <algorithm>

#include <QPainter>

#include "gui/Tema.hpp"

FaixaDaFila::FaixaDaFila(QWidget* pai) : QWidget(pai) {
    setMinimumHeight(104);
}

void FaixaDaFila::definirItens(std::vector<ItemDaFila> novosItens) {
    itens = std::move(novosItens);
    update();
}

void FaixaDaFila::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(tema::BORDA, 1));
    p.setBrush(tema::PAINEL);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    QFont pequena = font();
    pequena.setPointSizeF(8);
    pequena.setBold(true);
    p.setFont(pequena);
    p.setPen(tema::TEXTO_FRACO);
    p.drawText(QRectF(14, 6, 200, 18), Qt::AlignLeft | Qt::AlignVCenter, "◀ SAI PRIMEIRO (para a impressora)");
    p.drawText(QRectF(width() - 214, 6, 200, 18), Qt::AlignRight | Qt::AlignVCenter, "ENTRA AQUI ◀");

    if (itens.empty()) {
        p.setFont(font());
        p.drawText(QRectF(0, 24, width(), height() - 24), Qt::AlignCenter, "fila vazia: nenhum trabalho esperando");
        return;
    }

    const double largura = 84;
    const double altura = 54;
    const double espaco = 8;
    const double topo = 32;
    int cabem = std::max(1, static_cast<int>((width() - 28 + espaco) / (largura + espaco)));
    int mostrar = static_cast<int>(itens.size()) <= cabem ? static_cast<int>(itens.size()) : cabem - 1;

    QFont titulo = font();
    titulo.setPointSizeF(10.5);
    titulo.setBold(true);
    QFont detalhe = font();
    detalhe.setPointSizeF(8.5);

    for (int i = 0; i < mostrar; i++) {
        const ItemDaFila& item = itens[static_cast<size_t>(i)];
        QRectF caixa(14 + i * (largura + espaco), topo, largura, altura);
        QColor borda = i == 0 ? tema::AZUL : item.retomado ? tema::LARANJA : tema::BORDA;
        p.setPen(QPen(borda, i == 0 ? 2 : 1));
        p.setBrush(i == 0 ? QColor(0x1f, 0x3a, 0x66) : tema::PAINEL_ELEVADO);
        p.drawRoundedRect(caixa, 6, 6);
        p.setFont(titulo);
        p.setPen(Qt::white);
        p.drawText(caixa.adjusted(0, 6, 0, -altura / 2), Qt::AlignCenter, item.titulo);
        p.setFont(detalhe);
        p.setPen(item.retomado ? tema::LARANJA : tema::TEXTO_FRACO);
        p.drawText(caixa.adjusted(0, altura / 2, 0, -6), Qt::AlignCenter, item.detalhe);
    }
    if (mostrar < static_cast<int>(itens.size())) {
        QRectF caixa(14 + mostrar * (largura + espaco), topo, largura, altura);
        p.setPen(QPen(tema::BORDA, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(caixa, 6, 6);
        p.setFont(titulo);
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(caixa, Qt::AlignCenter, QString("+%1").arg(itens.size() - static_cast<size_t>(mostrar)));
    }
}
