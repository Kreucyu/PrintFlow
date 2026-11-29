#pragma once
// =============================================================================
// Graficos — três gráficos simples desenhados à mão com QPainter.
//
//   GraficoLinha  : uma ou mais séries ao longo do tempo (concluídos, fila...)
//   GraficoBarras : barras horizontais de 0 a 100% (utilização por impressora)
//   GraficoRosca  : proporções (estados dos trabalhos)
//
// Por que não o módulo Qt Charts? Seria mais uma dependência. Com QPainter
// são ~300 linhas que dá para ler de uma vez: cada gráfico só recebe
// números prontos e desenha. Nenhum gráfico calcula métrica.
// =============================================================================
#include <vector>

#include <QColor>
#include <QPointF>
#include <QString>
#include <QWidget>

// ----- Linha -----------------------------------------------------------------------
struct SerieDoGrafico {
    QString nome;
    QColor cor;
    std::vector<QPointF> pontos;  // x = tempo simulado (s), y = valor
    bool preencher = false;       // área sombreada abaixo da linha
};

class GraficoLinha : public QWidget {
    Q_OBJECT
public:
    explicit GraficoLinha(const QString& titulo, const QString& unidade = QString(), QWidget* pai = nullptr);
    void definirSeries(std::vector<SerieDoGrafico> novasSeries);
    void fixarMaximoY(double maximo) { maximoFixo = maximo; }  // ex.: 100 para porcentagens
    QSize minimumSizeHint() const override { return {280, 190}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    QString titulo;
    QString unidade;
    std::vector<SerieDoGrafico> series;
    double maximoFixo = 0.0;  // 0 = automático
};

// ----- Barras horizontais -------------------------------------------------------------
struct BarraDoGrafico {
    QString rotulo;
    double fracao = 0.0;  // 0..1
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

// ----- Rosca ----------------------------------------------------------------------------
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
