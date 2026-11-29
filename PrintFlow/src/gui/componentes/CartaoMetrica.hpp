#pragma once
// =============================================================================
// CartaoMetrica — um "card" do dashboard: título, valor grande e detalhe.
// A faixa colorida à esquerda indica o significado (verde ok, vermelho falha...).
// =============================================================================
#include <QColor>
#include <QFrame>

class QLabel;

class CartaoMetrica : public QFrame {
    Q_OBJECT
public:
    explicit CartaoMetrica(const QString& titulo, QWidget* pai = nullptr);

    void definir(const QString& valor, const QString& detalhe = QString(), const QColor& corDeDestaque = QColor());
    QString valor() const;  // usado pelo autoteste

private:
    QFrame* faixa;
    QLabel* rotuloValor;
    QLabel* rotuloDetalhe;
    QColor corAtual;
};
