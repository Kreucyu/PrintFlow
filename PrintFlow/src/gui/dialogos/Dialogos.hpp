#pragma once

#include <vector>

#include <QString>

#include "gui/TiposDaPonte.hpp"
#include "modelos/Processo.hpp"

class QWidget;

namespace dialogos {
struct DadosDaImpressora {
    QString nome;
    double velocidade = 2.0;
    int idWorker = 0;
};

struct DadosDaCarga {
    int processos = 5;
    int trabalhosPorProcesso = 5;
    int maximoDePaginas = 10;
};

bool novaImpressora(QWidget* pai, const PacoteDeEstado& pacote, DadosDaImpressora& dados);
bool novoWorker(QWidget* pai, QString& nome);
bool novoProcesso(QWidget* pai, QString& nome, std::vector<PedidoDeImpressao>& pedidos);
bool carga(QWidget* pai, DadosDaCarga& dados);
bool novaSimulacao(QWidget* pai, Configuracao& configuracao, bool& montarDemonstracao);
bool confirmar(QWidget* pai, const QString& titulo, const QString& texto, const QString& textoDoBotao);

QString lerPedidos(const QString& texto, std::vector<PedidoDeImpressao>& pedidos);
}
