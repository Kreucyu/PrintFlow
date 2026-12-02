// =====================================================================================================
// ARQUIVO: ListaDeNumeros.hpp
//
// O QUE É: uma grade "nome  valor  detalhe", em uma ou mais colunas (ex.: os indicadores do Dashboard).
// Cada linha é acessada pelo índice (a posição do nome na lista). Só aparência, sem conceito de SO.
// =====================================================================================================
#pragma once

#include <vector>

#include <QColor>
#include <QStringList>
#include <QWidget>

class QLabel;

class ListaDeNumeros : public QWidget {
    Q_OBJECT
public:
    // nomes = um texto por linha; colunas = em quantas colunas distribuir as linhas.
    ListaDeNumeros(const QStringList& nomes, int colunas, QWidget* pai = nullptr);

    void definir(int indice, const QString& valor, const QString& detalhe = QString(), const QColor& corDeAtencao = QColor());
    QString valor(int indice) const;

private:
    std::vector<QLabel*> valores;
    std::vector<QLabel*> detalhes;
};
