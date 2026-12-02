#pragma once

#include <vector>

#include "gui/paginas/Pagina.hpp"

class CartaoMetrica;
class GraficoBarras;
class GraficoLinha;
class GraficoRosca;
class QGridLayout;
class QLabel;

class PaginaDashboard : public Pagina {
    Q_OBJECT
public:
    explicit PaginaDashboard(PonteNucleo& ponte, QWidget* pai = nullptr);
    const CartaoMetrica* cartao(int indice) const { return cartoes[static_cast<size_t>(indice)]; }
    QString textoDaSaude() const;

protected:
    void atualizar(const PacoteDeEstado& pacote) override;
    void resizeEvent(QResizeEvent* evento) override;

private:
    void reorganizar();

    QLabel* pontoDaSaude;
    QLabel* textoSaude;
    QLabel* detalheDaSaude;
    std::vector<CartaoMetrica*> cartoes;
    GraficoLinha* graficoConcluidos;
    GraficoLinha* graficoThroughput;
    GraficoLinha* graficoFila;
    GraficoRosca* graficoEstados;
    GraficoBarras* graficoUtilizacao;
    QGridLayout* gradeDeCartoes;
    QGridLayout* gradeDeGraficos;
    int colunasDeCartoes = 0;
    int colunasDeGraficos = 0;
};
