// =====================================================================================================
// ARQUIVO: Graficos.hpp
//
// O QUE É: três gráficos simples, desenhados "na mão" com QPainter (sem biblioteca de gráficos):
//   GraficoLinha  : linhas ao longo do tempo (ex.: throughput, tamanho da fila);
//   GraficoBarras : barras horizontais de 0 a 100% (ex.: utilização de cada impressora);
//   GraficoRosca  : "pizza com furo" (ex.: quantos trabalhos em cada estado).
//
// CONCEITOS DE SO: [SO: OBSERVABILIDADE] os gráficos mostram as métricas do sistema ao longo do tempo
// (throughput, fila, utilização), que é como se avalia um escalonador na prática.
// =====================================================================================================
#pragma once

#include <vector>

#include <QColor>
#include <QPointF>
#include <QString>
#include <QWidget>

// Uma linha do gráfico: nome, cor e os pontos (x = tempo simulado, y = valor).
struct SerieDoGrafico {
    QString nome;
    QColor cor;
    std::vector<QPointF> pontos;
};

class GraficoLinha : public QWidget {
    Q_OBJECT
public:
    explicit GraficoLinha(const QString& titulo, const QString& unidade = QString(), QWidget* pai = nullptr);
    void definirSeries(std::vector<SerieDoGrafico> novasSeries);
    void fixarMaximoY(double maximo) { maximoFixo = maximo; }   // ex.: 1.0 para porcentagens (0 = automático)
    bool temDados() const;
    QSize minimumSizeHint() const override { return {260, temDados() ? 180 : 64}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    QString unidade;
    std::vector<SerieDoGrafico> series;
    double maximoFixo = 0.0;
};

// Uma barra: rótulo, tamanho (fração de 0 a 1), cor e o texto do valor mostrado ao lado.
struct BarraDoGrafico {
    QString rotulo;
    double fracao = 0.0;
    QColor cor;
    QString textoDoValor;
};

class GraficoBarras : public QWidget {
    Q_OBJECT
public:
    explicit GraficoBarras(const QString& titulo, QWidget* pai = nullptr);
    void definirBarras(std::vector<BarraDoGrafico> novasBarras);
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    std::vector<BarraDoGrafico> barras;
};

// Uma fatia da rosca: o tamanho é proporcional a "valor" em relação ao total.
struct FatiaDoGrafico {
    QString rotulo;
    double valor = 0.0;
    QColor cor;
};

class GraficoRosca : public QWidget {
    Q_OBJECT
public:
    explicit GraficoRosca(const QString& titulo, QWidget* pai = nullptr);
    void definirFatias(std::vector<FatiaDoGrafico> novasFatias);
    double total() const;
    QSize minimumSizeHint() const override { return {260, total() > 0.0 ? 180 : 64}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    std::vector<FatiaDoGrafico> fatias;
};
