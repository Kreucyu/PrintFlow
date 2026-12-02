#pragma once

#include <vector>

#include <QString>
#include <QWidget>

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
    QSize minimumSizeHint() const override { return {300, 104}; }

protected:
    void paintEvent(QPaintEvent* evento) override;

private:
    std::vector<ItemDaFila> itens;
};
