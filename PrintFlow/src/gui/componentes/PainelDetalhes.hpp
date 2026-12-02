#pragma once

#include <utility>
#include <vector>

#include <QFrame>
#include <QString>

#include "monitoramento/Monitoramento.hpp"

class QGridLayout;
class QLabel;
class QPlainTextEdit;
class QVBoxLayout;

class PainelDetalhes : public QFrame {
    Q_OBJECT
public:
    explicit PainelDetalhes(const QString& mensagemQuandoVazio, QWidget* pai = nullptr);

    void mostrarVazio();
    void definirCabecalho(const QString& titulo, const QString& estado, const QColor& corDoEstado);
    void definirCampos(const std::vector<std::pair<QString, QString>>& campos);
    void definirEventos(const std::vector<Evento>& eventosMaisRecentesPrimeiro);
    QVBoxLayout* areaExtra() const { return extra; }

private:
    QLabel* mensagemVazio;
    QWidget* conteudo;
    QLabel* titulo;
    QLabel* estado;
    QGridLayout* grade;
    std::vector<std::pair<QLabel*, QLabel*>> linhas;
    QVBoxLayout* extra;
    QPlainTextEdit* eventos;
    QString textoDosEventos;
};
