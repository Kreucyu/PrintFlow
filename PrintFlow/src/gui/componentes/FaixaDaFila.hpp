#pragma once
// =============================================================================
// FaixaDaFila — desenho da fila FIFO: o trabalho da ESQUERDA é o próximo a ser
// despachado; novos trabalhos entram pela DIREITA. Trabalhos que voltaram de
// uma interrupção aparecem com borda laranja. Só desenha: quem define a ordem
// é o núcleo (a faixa recebe a fila já na ordem do Spooler).
// =============================================================================
#include <vector>

#include <QString>
#include <QWidget>

struct ItemDaFila {
    QString titulo;   // ex.: "J12"
    QString detalhe;  // ex.: "30 pág"
    bool retomado = false;
};

class FaixaDaFila : public QWidget {
    Q_OBJECT
public:
    explicit FaixaDaFila(QWidget* pai = nullptr);
    void definirItens(std::vector<ItemDaFila> novosItens);
    QSize minimumSizeHint() const override { return {300, 104}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    std::vector<ItemDaFila> itens;
};
