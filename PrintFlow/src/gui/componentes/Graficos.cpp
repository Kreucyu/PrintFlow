// =====================================================================================================
// ARQUIVO: Graficos.cpp
//
// O QUE É: o desenho dos três gráficos (ver Graficos.hpp). Cada paintEvent segue o mesmo roteiro:
//   1) desenha o fundo e o título; 2) se não há dados, escreve uma mensagem e sai;
//   3) calcula a escala (converte valores em pixels); 4) desenha eixos, linhas/barras/fatias e legenda.
// Só aparência, sem conceito de SO. Tudo roda na thread da GUI.
// =====================================================================================================
#include "gui/componentes/Graficos.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include "gui/Tema.hpp"
#include "nucleo/Formatacao.hpp"

namespace {
double desenharMoldura(QPainter& p, const QWidget& w, const QString& titulo) {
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
    return 14 + QFontMetrics(fonte).horizontalAdvance(titulo);
}

QFont fontePequena(const QWidget& w) {
    QFont fonte = w.font();
    fonte.setPointSizeF(9);
    return fonte;
}

void desenharMensagemCentral(QPainter& p, const QWidget& w, const QString& texto) {
    p.setFont(fontePequena(w));
    p.setPen(tema::TEXTO_FRACO);
    p.drawText(QRectF(0, 30, w.width(), w.height() - 30), Qt::AlignCenter, texto);
}

double tetoRedondo(double valor) {
    if (valor <= 0.0) return 1.0;
    double potencia = std::pow(10.0, std::floor(std::log10(valor)));
    double fracao = valor / potencia;
    double bonito = fracao <= 1.0 ? 1.0 : fracao <= 2.0 ? 2.0 : fracao <= 2.5 ? 2.5 : fracao <= 5.0 ? 5.0 : 10.0;
    return bonito * potencia;
}

QString numero(double valor, double escala) {
    int casas = escala >= 10.0 ? 0 : escala >= 2.0 ? 1 : 2;
    return QString::fromStdString(decimal(valor, casas));
}
}

GraficoLinha::GraficoLinha(const QString& t, const QString& u, QWidget* pai) : QWidget(pai), titulo(t), unidade(u) {}

bool GraficoLinha::temDados() const {
    return std::any_of(series.begin(), series.end(), [](const SerieDoGrafico& s) { return !s.pontos.empty(); });
}

void GraficoLinha::definirSeries(std::vector<SerieDoGrafico> novasSeries) {
    const bool tinhaDados = temDados();
    series = std::move(novasSeries);
    if (temDados() != tinhaDados) updateGeometry();
    update();
}

void GraficoLinha::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const double fimDoTitulo = desenharMoldura(p, *this, titulo);
    if (!temDados()) {
        desenharMensagemCentral(p, *this, "sem dados ainda");
        return;
    }

    p.setFont(fontePequena(*this));
    QFontMetrics medidas(p.font());
    double larguraDaLegenda = 0.0;
    for (const SerieDoGrafico& serie : series) larguraDaLegenda += medidas.horizontalAdvance(serie.nome) + 26;
    const bool legendaEmbaixo = width() - 14 - larguraDaLegenda < fimDoTitulo + 12;
    const double yDaLegenda = legendaEmbaixo ? 32 : 14;
    double x = width() - 14;
    for (auto it = series.rbegin(); it != series.rend(); ++it) {
        x -= medidas.horizontalAdvance(it->nome);
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(QPointF(x, yDaLegenda + 9), it->nome);
        x -= 14;
        p.setPen(Qt::NoPen);
        p.setBrush(it->cor);
        p.drawRoundedRect(QRectF(x, yDaLegenda, 9, 9), 2, 2);
        x -= 12;
    }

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
    if (xMax - xMin < 1.0) xMax = xMin + 1.0;
    const double topo = maximoFixo > 0.0 ? maximoFixo : tetoRedondo(yMax * 1.1);

    const double topoDoPlot = legendaEmbaixo ? 54 : 38;
    const QRectF plot(58, topoDoPlot, width() - 58 - 16, height() - topoDoPlot - 26);
    auto mapear = [&](const QPointF& ponto) {
        return QPointF(plot.left() + (ponto.x() - xMin) / (xMax - xMin) * plot.width(),
                       plot.bottom() - ponto.y() / topo * plot.height());
    };

    for (int i = 0; i <= 4; i++) {
        double y = plot.bottom() - plot.height() * i / 4.0;
        p.setPen(QPen(tema::BORDA, 1, i == 0 ? Qt::SolidLine : Qt::DotLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(tema::TEXTO_FRACO);
        p.drawText(QRectF(4, y - 9, plot.left() - 10, 18), Qt::AlignRight | Qt::AlignVCenter,
                   numero(topo * i / 4.0, topo) + unidade);
    }

    p.drawText(QRectF(plot.left(), plot.bottom() + 4, 120, 18), Qt::AlignLeft,
               "t = " + QString::fromStdString(decimal(xMin, 0)) + " s");
    p.drawText(QRectF(plot.right() - 120, plot.bottom() + 4, 120, 18), Qt::AlignRight,
               "t = " + QString::fromStdString(decimal(xMax, 0)) + " s");

    p.setBrush(Qt::NoBrush);
    for (const SerieDoGrafico& serie : series) {
        if (serie.pontos.empty()) continue;
        QPainterPath caminho(mapear(serie.pontos.front()));
        for (size_t i = 1; i < serie.pontos.size(); i++) caminho.lineTo(mapear(serie.pontos[i]));
        p.setPen(QPen(serie.cor, 2));
        p.drawPath(caminho);
    }
}

GraficoBarras::GraficoBarras(const QString& t, QWidget* pai) : QWidget(pai), titulo(t) {}

void GraficoBarras::definirBarras(std::vector<BarraDoGrafico> novasBarras) {
    bool mudouQuantidade = novasBarras.size() != barras.size();
    barras = std::move(novasBarras);
    if (mudouQuantidade) updateGeometry();
    update();
}

QSize GraficoBarras::minimumSizeHint() const {
    if (barras.empty()) return {260, 64};
    return {260, 44 + static_cast<int>(barras.size()) * 28};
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
    const double larguraDoRotulo = 150;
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

GraficoRosca::GraficoRosca(const QString& t, QWidget* pai) : QWidget(pai), titulo(t) {}

double GraficoRosca::total() const {
    double soma = 0.0;
    for (const FatiaDoGrafico& fatia : fatias) soma += fatia.valor;
    return soma;
}

void GraficoRosca::definirFatias(std::vector<FatiaDoGrafico> novasFatias) {
    const bool tinhaDados = total() > 0.0;
    fatias = std::move(novasFatias);
    if ((total() > 0.0) != tinhaDados) updateGeometry();
    update();
}

void GraficoRosca::paintEvent(QPaintEvent*) {
    QPainter p(this);
    desenharMoldura(p, *this, titulo);
    const double soma = total();
    if (soma <= 0.0) {
        desenharMensagemCentral(p, *this, "nenhum trabalho ainda");
        return;
    }

    const double diametro = std::max(60.0, std::min(height() - 56.0, width() * 0.42));
    const double espessura = std::max(10.0, diametro * 0.16);
    QRectF circulo(24 + espessura / 2, 40 + (height() - 52 - diametro) / 2 + espessura / 2, diametro - espessura,
                   diametro - espessura);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(tema::PAINEL_ELEVADO, espessura, Qt::SolidLine, Qt::FlatCap));
    p.drawEllipse(circulo);
    int inicio = 90 * 16;
    for (const FatiaDoGrafico& fatia : fatias) {
        if (fatia.valor <= 0.0) continue;
        int abertura = -static_cast<int>(std::round(fatia.valor / soma * 360.0 * 16.0));
        p.setPen(QPen(fatia.cor, espessura, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(circulo, inicio, abertura);
        inicio += abertura;
    }

    QFont fonteGrande = font();
    fonteGrande.setPointSizeF(14);
    fonteGrande.setBold(true);
    p.setFont(fonteGrande);
    p.setPen(tema::TEXTO);
    p.drawText(circulo.adjusted(0, -10, 0, -10), Qt::AlignCenter, QString::number(static_cast<long long>(soma)));
    p.setFont(fontePequena(*this));
    p.setPen(tema::TEXTO_FRACO);
    p.drawText(circulo.adjusted(0, 20, 0, 20), Qt::AlignCenter, "trabalhos");

    double x = circulo.right() + espessura / 2 + 26;
    double y = 48;
    for (const FatiaDoGrafico& fatia : fatias) {
        p.setPen(Qt::NoPen);
        p.setBrush(fatia.cor);
        p.drawRoundedRect(QRectF(x, y + 4, 10, 10), 2, 2);
        p.setPen(tema::TEXTO);
        double porcento = fatia.valor / soma * 100.0;
        p.drawText(QRectF(x + 16, y, width() - x - 30, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1  %2  (%3%)")
                       .arg(fatia.rotulo)
                       .arg(static_cast<long long>(fatia.valor))
                       .arg(QString::fromStdString(decimal(porcento, 0))));
        y += 24;
    }
}
