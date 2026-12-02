// =====================================================================================================
// ARQUIVO: PaginaDashboard.hpp
//
// O QUE É: a página inicial, o "painel de controle": saúde do sistema, 4 indicadores principais
// (ocupação do spool, concluídos, throughput, espera média), gráficos e outros números.
// Conceitos de SO em PaginaDashboard.cpp.
// =====================================================================================================
#pragma once

#include <vector>

#include "gui/paginas/Pagina.hpp"

class CartaoMetrica;
class GraficoBarras;
class GraficoLinha;
class GraficoRosca;
class ListaDeNumeros;
class QFrame;
class QLabel;
class QPushButton;

class PaginaDashboard : public Pagina {
    Q_OBJECT
public:
    enum Indicador { OCUPACAO, CONCLUIDOS, THROUGHPUT, ESPERA };
    enum OutroNumero { RECEBIDOS, REJEITADOS, NA_DLQ, RETORNO, PICO_DA_FILA, PAGINAS, UTILIZACAO, WORKERS, IMPRESSORAS };

    explicit PaginaDashboard(PonteNucleo& ponte, QWidget* pai = nullptr);
    QString valor(Indicador indicador) const;
    QString valor(OutroNumero numero) const;
    QString textoDaSaude() const;
    bool graficosVisiveis() const;
    void mostrarMaisGraficos(bool mostrar);

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    QLabel* textoSaude;
    QLabel* motivoDaSaude;
    std::vector<CartaoMetrica*> indicadores;
    ListaDeNumeros* outrosNumeros;
    QWidget* graficos;
    QFrame* avisoSemTrabalhos;
    GraficoLinha* graficoFila;
    GraficoLinha* graficoConcluidos;
    QPushButton* botaoMaisGraficos;
    QWidget* maisGraficos;
    GraficoLinha* graficoThroughput;
    GraficoRosca* graficoEstados;
    GraficoBarras* graficoUtilizacao;
};
