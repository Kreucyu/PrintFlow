// =====================================================================================================
// ARQUIVO: Dialogos.hpp
//
// O QUE É: as janelinhas de formulário da GUI (nova impressora, novo worker, novo processo, carga
// aleatória, nova simulação e confirmação). Cada função abre o diálogo, espera o usuário e devolve
// true se ele clicou em OK (os dados preenchidos voltam pelos parâmetros "&", como "out" do C#).
//
// Os diálogos NÃO executam nada no núcleo: só coletam dados. Quem envia o comando é a página que abriu
// o diálogo (pela ponte). Os valores são conferidos com as mesmas regras de nucleo/Validacao.hpp.
// =====================================================================================================
#pragma once

#include <vector>

#include <QString>

#include "gui/TiposDaPonte.hpp"
#include "modelos/Processo.hpp"

class QWidget;

namespace dialogos {
struct DadosDaImpressora {
    QString nome;
    double velocidade = 2.0;   // páginas por segundo
    int idWorker = 0;          // 0 = o primeiro worker
};

// "Carga" = cria vários processos de uma vez, com trabalhos de tamanho aleatório.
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

// Converte o texto digitado ("arquivo.pdf 10 2.5", um pedido por linha) em pedidos de impressão.
// Devolve "" se deu certo, ou a mensagem de erro.
QString lerPedidos(const QString& texto, std::vector<PedidoDeImpressao>& pedidos);
}
