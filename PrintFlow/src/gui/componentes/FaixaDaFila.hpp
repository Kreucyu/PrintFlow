// =====================================================================================================
// ARQUIVO: FaixaDaFila.hpp
//
// O QUE É: o desenho da FILA DO SPOOL como uma fileira de caixinhas (página "Spool"). A caixa da
// esquerda é a próxima a sair (contorno azul); trabalhos que voltaram depois de uma interrupção ficam
// com contorno laranja.
//
// CONCEITOS DE SO: [SO: SPOOLING] / [SO: PRODUTOR-CONSUMIDOR] é a fila (o buffer) desenhada:
// os produtores colocam à direita ("entra aqui") e o consumidor tira da esquerda ("sai primeiro") = FIFO.
// =====================================================================================================
#pragma once

#include <vector>

#include <QString>
#include <QWidget>

// Uma caixinha: o nome do trabalho (ex.: "J7"), um detalhe (ex.: "12 pág") e se ele foi RETOMADO
// (voltou para a fila depois de ser interrompido, com o progresso salvo).
struct ItemDaFila {
    QString titulo;
    QString detalhe;
    bool retomado = false;
};

class FaixaDaFila : public QWidget {
    Q_OBJECT
public:
    explicit FaixaDaFila(QWidget* pai = nullptr);
    void definirItens(std::vector<ItemDaFila> novosItens);
    QSize minimumSizeHint() const override { return {300, 94}; }

protected:
    // Chamado pelo Qt sempre que o componente precisa ser redesenhado (≈ paintComponent do Swing /
    // OnPaint do WinForms). Aqui a gente desenha "na mão" com o QPainter.
    void paintEvent(QPaintEvent* evento) override;

private:
    std::vector<ItemDaFila> itens;
};
