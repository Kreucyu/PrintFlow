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
    botaoReenviar = criarBotao("↻  Reenviar para a fila", "primario", this);
    auto* barra = new QHBoxLayout();
    barra->addWidget(botaoReenviar);
    barra->addStretch();

    // Processo e interrupções ficam no painel de detalhes (sobra espaço para o motivo).
    lista = new Tabela({"ID", "Arquivo", "Páginas", "Tentativas", "Falhas", "Entrou na DLQ", "Última impressora", "Motivo"},
                       this);
    lista->definirMensagemVazia("DLQ vazia: nenhum trabalho passou do limite de falhas.");
    const int larguras[] = {56, 130, 100, 80, 60, 104, 120, 280};
    for (int i = 0; i < 8; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(7);  // "Motivo"
    detalhes = new PainelDetalhes("Selecione um trabalho da DLQ.", this);

    auto* divisor = new QSplitter(Qt::Horizontal, this);
    divisor->addWidget(lista);
    divisor->addWidget(detalhes);
    divisor->setStretchFactor(0, 3);
    divisor->setStretchFactor(1, 1);
    divisor->setSizes({900, 320});
    divisor->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Um trabalho vai para a DLQ quando atinge o limite de FALHAS (falha de impressora ou worker OFFLINE). "
        "Remover impressora não conta como falha. Reenviar devolve o trabalho à fila com as falhas zeradas e as "
        "páginas já confirmadas preservadas; é preciso haver vaga no spool.", this));
    layout->addWidget(divisor, 1);

    connect(botaoReenviar, &QPushButton::clicked, this, [this] {
        int id = lista->chaveSelecionada().toInt();
        if (id > 0) reenviar(id);
    });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        botaoReenviar->setEnabled(simulacaoAtiva() && !lista->chaveSelecionada().isEmpty());
        atualizarDetalhes();
    });
    botaoReenviar->setEnabled(false);
}

int PaginaDLQ::reenviar(int idTrabalho) {
    return pedir(QString("Reenviar %1 da DLQ").arg(qtrabalho(idTrabalho)), [idTrabalho](PrintFlow& sistema) {
        std::string erro;
        return sistema.reenviarDaDLQ(idTrabalho, erro)
                   ? ResultadoComando::sucesso(qtrabalho(idTrabalho) + " voltou para a fila")
                   : ResultadoComando::falha(qtexto(erro));
    });
}

void PaginaDLQ::atualizar(const PacoteDeEstado& pacote, const Historico& h) {
    historico = &h;
    std::vector<LinhaDaTabela> linhas;
    for (const TrabalhoImpressao& t : pacote.foto.spooler.dlq) {
        linhas.push_back({QString::number(t.id),
                          {celulaNumero(t.id, qtrabalho(t.id)),
                           celulaTexto(qtexto(t.nomeArquivo), QColor(), true),
                           celulaNumero(t.paginasRestantes, QString("faltam %1/%2").arg(t.paginasRestantes).arg(t.totalPaginas)),
                           // na DLQ, toda tentativa terminou interrompida: tentativas = interrupções
                           celulaNumero(t.interrupcoes, QString::number(t.interrupcoes)),
                           celulaNumero(t.falhas, QString::number(t.falhas), tema::VERMELHO),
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
    std::vector<Evento> relacionados;
    if (historico != nullptr) {
        const std::string marca = nomeDoTrabalho(t->id);
        const auto& eventos = historico->eventos();
        for (auto it = eventos.rbegin(); it != eventos.rend() && relacionados.size() < 60; ++it) {
            if (it->origem == marca || it->mensagem.rfind(marca + " ", 0) == 0) relacionados.push_back(*it);
        }
    }
    detalhes->definirEventos(relacionados);
}
