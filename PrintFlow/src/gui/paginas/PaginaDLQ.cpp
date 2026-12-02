// =====================================================================================================
// ARQUIVO: PaginaDLQ.cpp
//
// O QUE É: a página "DLQ". Tabela dos trabalhos que falharam demais, painel de detalhes e o botão
// "Reenviar para a fila".
//
// CONCEITOS DE SO:
//   [SO: TOLERÂNCIA A FALHAS] em vez de tentar para sempre um trabalho que sempre falha (o que travaria
//   impressoras e a fila), ele é separado na DLQ com o motivo, e uma pessoa decide o que fazer.
//   [SO: SEMÁFORO] ao ir para a DLQ, o trabalho DEVOLVE a vaga do spool (UP em "vagas"). Para reenviar,
//   ele precisa pegar uma vaga de novo; se o spool estiver cheio, o reenvio é recusado.
//   [SO: CHECKPOINT] as páginas já confirmadas são preservadas: o reenvio continua de onde parou.
// =====================================================================================================
#include "gui/paginas/PaginaDLQ.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/PainelDetalhes.hpp"
#include "gui/componentes/Tabela.hpp"

PaginaDLQ::PaginaDLQ(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoReenviar = criarBotao("Reenviar para a fila", "primario", this);
    auto* barra = criarBarra({botaoReenviar});
    barra->addStretch();

    lista = new Tabela({"ID", "Arquivo", "Páginas", "Tentativas", "Falhas", "Entrou na DLQ", "Última impressora", "Motivo"},
                       this);
    lista->definirMensagemVazia("DLQ vazia: nenhum trabalho passou do limite de falhas.");
    lista->definirColunas({56, 120, 96, 80, 60, 100, 120, 190}, 7);
    detalhes = new PainelDetalhes(this);

    auto* divisor = criarDivisor(Qt::Horizontal, lista, detalhes);
    divisor->setSizes({880, 340});

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Um trabalho vai para a DLQ quando atinge o limite de FALHAS (falha de impressora ou worker OFFLINE). "
        "Remover impressora não conta como falha. Reenviar devolve o trabalho à fila com as falhas zeradas e as "
        "páginas já confirmadas preservadas; é preciso haver vaga no spool. Selecione um trabalho da DLQ para ver "
        "os detalhes.", this));
    layout->addWidget(divisor, 1);

    aoClicar(botaoReenviar, lista, [this](int id) { reenviar(id); });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        botaoReenviar->setEnabled(simulacaoAtiva() && !lista->chaveSelecionada().isEmpty());
        atualizarDetalhes();
    });
    botaoReenviar->setEnabled(false);
}

// [SO: TROCA DE MENSAGENS] Envia o pedido de reenvio para a thread Executor; o "erro" explica uma recusa
// (ex.: spool cheio ou sistema encerrado).
int PaginaDLQ::reenviar(int idTrabalho) {
    return pedir(QString("Reenviar %1 da DLQ").arg(qtrabalho(idTrabalho)), [idTrabalho](PrintFlow& sistema) {
        std::string erro;
        return sistema.reenviarDaDLQ(idTrabalho, erro)
                   ? ResultadoComando::sucesso(qtrabalho(idTrabalho) + " voltou para a fila")
                   : ResultadoComando::falha(qtexto(erro));
    });
}

void PaginaDLQ::atualizar(const PacoteDeEstado& pacote) {
    std::vector<LinhaDaTabela> linhas;
    for (const TrabalhoImpressao& t : pacote.foto.spooler.dlq) {
        linhas.push_back({QString::number(t.id),
                          {celulaNumero(t.id, qtrabalho(t.id)),
                           celulaTexto(qtexto(t.nomeArquivo), QColor(), true),
                           celulaNumero(t.paginasRestantes, QString("faltam %1/%2").arg(t.paginasRestantes).arg(t.totalPaginas)),
                           celulaInteiro(t.interrupcoes),
                           celulaInteiro(t.falhas, tema::VERMELHO),
                           celulaNumero(t.entrouNaDLQEm, qinstante(t.entrouNaDLQEm)),
                           celulaTexto(qtexto(t.impressora)),
                           celulaTexto(qtexto(t.motivoDaFalha), tema::TEXTO_FRACO)}});
    }
    lista->atualizar(std::move(linhas));
    botaoReenviar->setEnabled(simulacaoAtiva() && !lista->chaveSelecionada().isEmpty());
    atualizarDetalhes();
}

void PaginaDLQ::atualizarDetalhes() {
    int id = lista->chaveSelecionada().toInt();
    const TrabalhoImpressao* t = nullptr;
    if (ultimo) {
        for (const TrabalhoImpressao& candidato : ultimo->foto.spooler.dlq) {
            if (candidato.id == id) t = &candidato;
        }
    }
    if (t == nullptr) {
        detalhes->mostrarVazio();
        return;
    }
    detalhes->definirCabecalho(qtrabalho(t->id) + "  " + qtexto(t->nomeArquivo), "FALHOU (na DLQ)", tema::VERMELHO);
    detalhes->definirCampos({
        {"Motivo", qtexto(t->motivoDaFalha)},
        {"Processo", QString("#%1 %2").arg(t->idProcesso).arg(qtexto(t->nomeProcesso))},
        {"Páginas", QString("%1 confirmadas de %2 (preservadas)").arg(t->paginasImpressas()).arg(t->totalPaginas)},
        {"Falhas / interrupções", QString("%1 / %2").arg(t->falhas).arg(t->interrupcoes)},
        {"Entrou na DLQ", qinstante(t->entrouNaDLQEm)},
        {"Chegou ao spool", qinstante(t->chegada)},
    });
    detalhes->definirEventos(historico->eventosDoTrabalho(t->id));
}
