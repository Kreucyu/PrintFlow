// =====================================================================================================
// ARQUIVO: PainelDetalhes.hpp
//
// O QUE É: o painel da DIREITA nas páginas de Impressoras, Workers, Trabalhos e DLQ. Quando o usuário
// seleciona uma linha da tabela, ele mostra os detalhes do item: título + estado colorido, uma lista
// de campos "nome: valor", uma área extra (botões, mini-gráfico) e os eventos mais recentes do item.
//
// CONCEITOS DE SO: [SO: PCB] para um trabalho, os campos mostrados são praticamente o "bloco de
// controle" dele (estado, páginas restantes, falhas, interrupções, tempos). [SO: OBSERVABILIDADE]
// =====================================================================================================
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
    explicit PainelDetalhes(QWidget* pai = nullptr);

    // Cada página chama estes métodos, nesta ordem, sempre que chega um pacote novo.
    void mostrarVazio();   // nada selecionado
    void definirCabecalho(const QString& titulo, const QString& estado, const QColor& corDoEstado);
    void definirCampos(const std::vector<std::pair<QString, QString>>& campos);
    void definirEventos(const std::vector<Evento>& eventosMaisRecentesPrimeiro);
    QVBoxLayout* areaExtra() const { return extra; }   // onde cada página coloca seus botões próprios

private:
    QWidget* conteudo;
    QLabel* titulo;
    QLabel* estado;
    QGridLayout* grade;
    std::vector<std::pair<QLabel*, QLabel*>> linhas;   // (rótulo, valor) de cada campo, reaproveitados
    QVBoxLayout* extra;
    QPlainTextEdit* eventos;
    QString textoDosEventos;   // guarda o último texto para só redesenhar quando mudar
};
