// =====================================================================================================
// ARQUIVO: CartaoMetrica.hpp
//
// O QUE É: um "cartão" com um número grande (ex.: "Throughput  12,5/min") usado no Dashboard.
// É um componente visual reutilizável (≈ um JPanel/UserControl próprio). Não tem conceito de SO.
// =====================================================================================================
#pragma once

#include <QColor>
#include <QWidget>

class QLabel;

// [C++] ": public QWidget" = herda de QWidget, a classe-base de tudo que aparece na tela no Qt.
class CartaoMetrica : public QWidget {
    Q_OBJECT
public:
    explicit CartaoMetrica(const QString& titulo, QWidget* pai = nullptr);

    // Troca o valor, o texto pequeno embaixo e (opcional) a cor do valor para chamar atenção.
    void definir(const QString& valor, const QString& detalhe = QString(), const QColor& corDeAtencao = QColor());
    QString valor() const;

private:
    QLabel* rotuloValor;
    QLabel* rotuloDetalhe;
};
