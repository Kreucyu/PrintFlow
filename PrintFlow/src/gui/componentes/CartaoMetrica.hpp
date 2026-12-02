#pragma once

#include <QColor>
#include <QFrame>

class QLabel;

class CartaoMetrica : public QFrame {
    Q_OBJECT
public:
    explicit CartaoMetrica(const QString& titulo, QWidget* pai = nullptr);

    void definir(const QString& valor, const QString& detalhe = QString(), const QColor& corDeDestaque = QColor());
    QString valor() const;

private:
    QFrame* faixa;
    QLabel* rotuloValor;
    QLabel* rotuloDetalhe;
    QColor corAtual;
};
