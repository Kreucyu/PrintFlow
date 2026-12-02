#pragma once

#include <QColor>
#include <QWidget>

class QLabel;

class CartaoMetrica : public QWidget {
    Q_OBJECT
public:
    explicit CartaoMetrica(const QString& titulo, QWidget* pai = nullptr);

    void definir(const QString& valor, const QString& detalhe = QString(), const QColor& corDeAtencao = QColor());
    QString valor() const;

private:
    QLabel* rotuloValor;
    QLabel* rotuloDetalhe;
};
