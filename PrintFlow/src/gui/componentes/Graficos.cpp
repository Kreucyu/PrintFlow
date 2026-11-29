#include "gui/componentes/Graficos.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include "gui/Tema.hpp"
#include "nucleo/Formatacao.hpp"

namespace {

// Fundo, borda e título comuns aos três gráficos.
void desenharMoldura(QPainter& p, const QWidget& w, const QString& titulo) {
    p.setRenderHint(QPainter::Antialiasing);
    QRectF area = QRectF(w.rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(tema::BORDA, 1));
    p.setBrush(tema::PAINEL);
    p.drawRoundedRect(area, 8, 8);

    QFont fonte = w.font();
    fonte.setPointSizeF(10);
    fonte.setBold(true);
    p.setFont(fonte);
    p.setPen(tema::TEXTO);
    p.drawText(QRectF(14, 8, w.width() - 28, 22), Qt::AlignLeft | Qt::AlignVCenter, titulo);
}

QFont fontePequena(const QWidget& w) {
    QFont fonte = w.font();
    fonte.setPointSizeF(8.5);
    return fonte;
}

void desenharMensagemCentral(QPainter& p, const QWidget& w, const QString& texto) {
    p.setFont(fontePequena(w));
    p.setPen(tema::TEXTO_FRACO);
    p.drawText(QRectF(0, 30, w.width(), w.height() - 30), Qt::AlignCenter, texto);
}

// Arredonda para cima num valor "bonito" para o topo do eixo (1, 2, 2,5, 5, 10 × 10^n).
double tetoRedondo(double valor) {
    if (valor <= 0.0) return 1.0;
    double potencia = std::pow(10.0, std::floor(std::log10(valor)));
    double fracao = valor / potencia;
    double bonito = fracao <= 1.0 ? 1.0 : fracao <= 2.0 ? 2.0 : fracao <= 2.5 ? 2.5 : fracao <= 5.0 ? 5.0 : 10.0;
    return bonito * potencia;
}

// Casas decimais conforme o tamanho do eixo (ex.: topo 1 -> 0,25 0,50 0,75).
QString numero(double valor, double escala) {
    int casas = escala >= 10.0 ? 0 : escala >= 2.0 ? 1 : 2;
    return QString::fromStdString(decimal(valor, casas));
}

}  // namespace

// =============================================================================
// GraficoLinha
// =============================================================================
GraficoLinha::GraficoLinha(const QString& t, const QString& u, QWidget* pai) : QWidget(pai), titulo(t), unidade(u) {}

void GraficoLinha::definirSeries(std::vector<SerieDoGrafico> novasSeries) {
    series = std::move(novasSeries);
    update();  // pede um redesenho (paintEvent)
}

void GraficoLinha::paintEvent(QPaintEvent*) {
    QPainter p(this);
    desenharMoldura(p, *this, titulo);

    // Legenda no canto superior direito.
    p.setFont(fontePequena(*this));
    QFontMetrics medidas(p.font());
    double x = width() - 14;
    for (auto it = series.rbegin(); it != series.rend(); ++it) {
        x -= medidas.horizontalAdvance(it->nome);
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(QPointF(x, 23), it->nome);
        x -= 14;
        p.setPen(Qt::NoPen);
        p.setBrush(it->cor);
        p.drawRoundedRect(QRectF(x, 14, 9, 9), 2, 2);
        x -= 12;
    }

    // Faixa de valores de todas as séries.
    double xMin = std::numeric_limits<double>::max();
    double xMax = std::numeric_limits<double>::lowest();
    double yMax = 0.0;
    for (const SerieDoGrafico& serie : series) {
        for (const QPointF& ponto : serie.pontos) {
            xMin = std::min(xMin, ponto.x());
            xMax = std::max(xMax, ponto.x());
            yMax = std::max(yMax, ponto.y());
        }
    }
    if (xMin > xMax) {
        desenharMensagemCentral(p, *this, "aguardando dados da simulação...");
        return;
    }
    if (xMax - xMin < 1.0) xMax = xMin + 1.0;
    const double topo = maximoFixo > 0.0 ? maximoFixo : tetoRedondo(yMax * 1.1);

    const QRectF plot(58, 38, width() - 58 - 16, height() - 38 - 26);
    auto mapear = [&](const QPointF& ponto) {
        return QPointF(plot.left() + (ponto.x() - xMin) / (xMax - xMin) * plot.width(),
                       plot.bottom() - ponto.y() / topo * plot.height());
    };

    // Grade horizontal e rótulos do eixo Y.
    for (int i = 0; i <= 4; i++) {
        double y = plot.bottom() - plot.height() * i / 4.0;
        p.setPen(QPen(tema::BORDA, 1, i == 0 ? Qt::SolidLine : Qt::DotLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(QRectF(4, y - 9, plot.left() - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
                   numero(topo * i / 4.0, topo) + unidade);
    }
    // Rótulos do eixo X (tempo simulado).
    p.drawText(QRectF(plot.left(), plot.bottom() + 4, 120, 18), Qt::AlignLeft,
               "t = " + QString::fromStdString(decimal(xMin, 0)) + " s");
    p.drawText(QRectF(plot.right() - 120, plot.bottom() + 4, 120, 18), Qt::AlignRight,
               "t = " + QString::fromStdString(decimal(xMax, 0)) + " s");

    // Séries.
    for (const SerieDoGrafico& serie : series) {
        if (serie.pontos.empty()) continue;
        QPainterPath caminho(mapear(serie.pontos.front()));
        for (size_t i = 1; i < serie.pontos.size(); i++) caminho.lineTo(mapear(serie.pontos[i]));
        if (serie.preencher && serie.pontos.size() > 1) {
            QPainterPath area = caminho;
            area.lineTo(mapear(QPointF(serie.pontos.back().x(), 0)));
            area.lineTo(mapear(QPointF(serie.pontos.front().x(), 0)));
            area.closeSubpath();
            QLinearGradient degrade(plot.topLeft(), plot.bottomLeft());
            QColor forte = serie.cor;
            forte.setAlpha(80);
            QColor fraco = serie.cor;
            fraco.setAlpha(0);
            degrade.setColorAt(0, forte);
            degrade.setColorAt(1, fraco);
            p.setPen(Qt::NoPen);
            p.setBrush(degrade);
            p.drawPath(area);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(serie.cor, 2));
        p.drawPath(caminho);
    }
}

// =============================================================================
// GraficoBarras
// =============================================================================
GraficoBarras::GraficoBarras(const QString& t, QWidget* pai) : QWidget(pai), titulo(t) {}

void GraficoBarras::definirBarras(std::vector<BarraDoGrafico> novasBarras) {
    bool mudouQuantidade = novasBarras.size() != barras.size();
    barras = std::move(novasBarras);
    if (mudouQuantidade) updateGeometry();  // a altura mínima depende do número de barras
    update();
}

QSize GraficoBarras::minimumSizeHint() const {
    int altura = 48 + static_cast<int>(std::max<size_t>(barras.size(), 3)) * 28;
    return {280, std::max(190, altura)};
}

void GraficoBarras::paintEvent(QPaintEvent*) {
    QPainter p(this);
    desenharMoldura(p, *this, titulo);
    if (barras.empty()) {
        desenharMensagemCentral(p, *this, "nenhuma impressora cadastrada");
        return;
    }
    p.setFont(fontePequena(*this));
    QFontMetrics medidas(p.font());
    const double larguraDoRotulo = 130;
    const double larguraDoValor = 56;
    for (size_t i = 0; i < barras.size(); i++) {
        const BarraDoGrafico& barra = barras[i];
        double y = 42 + static_cast<double>(i) * 28;
        p.setPen(tema::TEXTO);
        p.drawText(QRectF(14, y, larguraDoRotulo - 8, 20), Qt::AlignLeft | Qt::AlignVCenter,
                   medidas.elidedText(barra.rotulo, Qt::ElideRight, static_cast<int>(larguraDoRotulo - 8)));
        QRectF trilho(14 + larguraDoRotulo, y + 6, width() - 28 - larguraDoRotulo - larguraDoValor, 8);
        p.setPen(Qt::NoPen);
        p.setBrush(tema::PAINEL_ELEVADO);
        p.drawRoundedRect(trilho, 4, 4);
        double fracao = std::clamp(barra.fracao, 0.0, 1.0);
        if (fracao > 0.0) {
            p.setBrush(barra.cor);
            p.drawRoundedRect(QRectF(trilho.left(), trilho.top(), std::max(4.0, trilho.width() * fracao), trilho.height()), 4, 4);
        }
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(QRectF(width() - 14 - larguraDoValor, y, larguraDoValor, 20), Qt::AlignRight | Qt::AlignVCenter,
                   barra.textoDoValor);
    }
}

// =============================================================================
// GraficoRosca
// =============================================================================
GraficoRosca::GraficoRosca(const QString& t, QWidget* pai) : QWidget(pai), titulo(t) {}

void GraficoRosca::definirFatias(std::vector<FatiaDoGrafico> novasFatias) {
    fatias = std::move(novasFatias);
    update();
}

void GraficoRosca::paintEvent(QPaintEvent*) {
    QPainter p(this);
    desenharMoldura(p, *this, titulo);
    double total = 0.0;
    for (const FatiaDoGrafico& fatia : fatias) total += fatia.valor;
    if (total <= 0.0) {
        desenharMensagemCentral(p, *this, "nenhum trabalho ainda");
        return;
    }

    const double diametro = std::max(60.0, std::min(height() - 64.0, width() * 0.42));
    const double espessura = std::max(10.0, diametro * 0.16);
    QRectF circulo(24 + espessura / 2, 40 + (height() - 52 - diametro) / 2 + espessura / 2, diametro - espessura,
                   diametro - espessura);

    // Anel de fundo + uma fatia por estado (ângulos em 1/16 de grau, como o Qt pede).
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(tema::PAINEL_ELEVADO, espessura, Qt::SolidLine, Qt::FlatCap));
    p.drawEllipse(circulo);
    int inicio = 90 * 16;
    for (const FatiaDoGrafico& fatia : fatias) {
        if (fatia.valor <= 0.0) continue;
        int abertura = -static_cast<int>(std::round(fatia.valor / total * 360.0 * 16.0));
        p.setPen(QPen(fatia.cor, espessura, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(circulo, inicio, abertura);
        inicio += abertura;
    }

    // Total no meio.
    QFont fonteGrande = font();
    fonteGrande.setPointSizeF(15);
    fonteGrande.setBold(true);
    p.setFont(fonteGrande);
    p.setPen(Qt::white);
    p.drawText(circulo.adjusted(0, -10, 0, -10), Qt::AlignCenter, QString::number(static_cast<long long>(total)));
    p.setFont(fontePequena(*this));
    p.setPen(tema::TEXTO_FRACO);
    p.drawText(circulo.adjusted(0, 22, 0, 22), Qt::AlignCenter, "trabalhos");

    // Legenda.
    double x = circulo.right() + espessura / 2 + 26;
    double y = 50;
    for (const FatiaDoGrafico& fatia : fatias) {
        p.setPen(Qt::NoPen);
        p.setBrush(fatia.cor);
        p.drawRoundedRect(QRectF(x, y + 4, 10, 10), 2, 2);
        p.setPen(tema::TEXTO);
        double porcento = fatia.valor / total * 100.0;
        p.drawText(QRectF(x + 16, y, width() - x - 30, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1  %2  (%3%)")
                       .arg(fatia.rotulo)
                       .arg(static_cast<long long>(fatia.valor))
                       .arg(QString::fromStdString(decimal(porcento, 0))));
        y += 24;
    }
}
