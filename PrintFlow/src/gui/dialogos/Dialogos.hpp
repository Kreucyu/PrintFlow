#pragma once
// =============================================================================
// Dialogos — janelas pequenas que coletam dados do usuário.
//
// Cada função abre o diálogo, espera o usuário confirmar e devolve os valores.
// Elas NÃO chamam o núcleo: quem chama monta o comando e envia pela ponte.
// =============================================================================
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

// Devolve false se o usuário cancelar.
bool novaImpressora(QWidget* pai, const PacoteDeEstado& pacote, DadosDaImpressora& dados);
bool novoWorker(QWidget* pai, QString& nome);
bool novoProcesso(QWidget* pai, QString& nome, std::vector<PedidoDeImpressao>& pedidos);
bool carga(QWidget* pai, DadosDaCarga& dados);
bool novaSimulacao(QWidget* pai, Configuracao& configuracao, bool& montarDemonstracao);
bool confirmar(QWidget* pai, const QString& titulo, const QString& texto, const QString& textoDoBotao);

// Lê o texto do diálogo "Novo processo" (uma linha por arquivo) com as mesmas
// regras da CLI. Devolve a mensagem de erro, ou vazio se deu certo. É separada
// da janela para o autoteste poder verificá-la sem ninguém clicar.
QString lerPedidos(const QString& texto, std::vector<PedidoDeImpressao>& pedidos);

}  // namespace dialogos
