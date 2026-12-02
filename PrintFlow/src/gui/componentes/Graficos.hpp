#pragma once

#include <vector>

#include <QColor>
#include <QPointF>
#include <QString>
#include <QWidget>

struct SerieDoGrafico {
    QString nome;
    QColor cor;
    std::vector<QPointF> pontos;
    bool preencher = false;
};

class GraficoLinha : public QWidget {
    Q_OBJECT
public:
    explicit GraficoLinha(const QString& titulo, const QString& unidade = QString(), QWidget* pai = nullptr);
    void definirSeries(std::vector<SerieDoGrafico> novasSeries);
    void fixarMaximoY(double maximo) { maximoFixo = maximo; }
    QSize minimumSizeHint() const override { return {280, 190}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    QString unidade;
    std::vector<SerieDoGrafico> series;
    double maximoFixo = 0.0;
};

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
    QSize minimumSizeHint() const override { return {280, 190}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    std::vector<FatiaDoGrafico> fatias;
};
