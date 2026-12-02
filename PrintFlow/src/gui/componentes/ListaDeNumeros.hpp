#pragma once

#include <vector>

#include <QColor>
#include <QStringList>
#include <QWidget>

class QLabel;

class ListaDeNumeros : public QWidget {
    Q_OBJECT
public:
    ListaDeNumeros(const QStringList& nomes, int colunas, QWidget* pai = nullptr);

    void definir(int indice, const QString& valor, const QString& detalhe = QString(), const QColor& corDeAtencao = QColor());
    QString valor(int indice) const;

private:
    std::vector<QLabel*> valores;
    std::vector<QLabel*> detalhes;
};
