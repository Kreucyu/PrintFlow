// =====================================================================================================
// ARQUIVO: PaginaWorkers.cpp
//
// O QUE É: a página "Workers". Um worker é a "máquina" que hospeda impressoras e manda HEARTBEATS
// ("estou vivo") periodicamente. Botões: adicionar, simular falha (para os heartbeats), recuperar e remover.
//
// CONCEITOS DE SO:
//   [SO: TOLERÂNCIA A FALHAS] detecção de falha por heartbeat + timeout, feita pela thread do
//   Verificador de Saúde no núcleo.
//   [SO: ESTADOS] a máquina de estados do worker (explicada em explicacaoDoEstado, logo abaixo):
//   ONLINE -> DEGRADED (atrasou) -> OFFLINE (passou do timeout: trabalhos voltam à fila)
//   -> RECOVERING (voltou a responder) -> ONLINE (depois de N heartbeats seguidos).
// =====================================================================================================
#include "gui/paginas/PaginaWorkers.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/PainelDetalhes.hpp"
#include "gui/componentes/Tabela.hpp"
#include "gui/dialogos/Dialogos.hpp"

namespace {
QString explicacaoDoEstado(EstadoWorker estado, int heartbeatsParaRecuperar) {
    switch (estado) {
        case EstadoWorker::ONLINE:     return "respondendo; recebe trabalhos novos";
        case EstadoWorker::DEGRADED:   return "heartbeat atrasado; termina o que tem, mas não recebe trabalhos novos";
        case EstadoWorker::OFFLINE:    return "passou do timeout; os trabalhos dele voltaram para a fila";
        case EstadoWorker::RECOVERING:
            return QString("voltou a responder; precisa de %1 heartbeats seguidos para voltar a ONLINE").arg(heartbeatsParaRecuperar);
    }
    return {};
}
}

PaginaWorkers::PaginaWorkers(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoAdicionar = criarBotao("Adicionar worker", "primario", this);
    botaoFalha = criarBotao("Simular falha", "", this);
    botaoRecuperar = criarBotao("Recuperar", "", this);
    botaoRemover = criarBotao("Remover", "perigo", this);
    auto* barra = criarBarra({botaoAdicionar, botaoFalha, botaoRecuperar, botaoRemover});
    barra->addStretch();

    lista = new Tabela({"ID", "Nome", "Estado", "Heartbeat", "Capacidade", "Impressoras", "Trabalhos ativos", "Falha simulada"}, this);
    lista->definirMensagemVazia("Nenhum worker.");
    lista->definirColunas({40, 110, 104, 96, 96, 140, 116, 110}, 5);

    detalhes = new PainelDetalhes(this);

    auto* divisor = criarDivisor(Qt::Horizontal, lista, detalhes);
    divisor->setSizes({880, 340});

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Simular falha: o worker para de mandar heartbeat e suas impressoras param de confirmar páginas. "
        "O verificador de saúde percebe pelo atraso: ONLINE → DEGRADED → OFFLINE (trabalhos voltam à fila). "
        "Recuperar: os heartbeats voltam → RECOVERING → ONLINE. Selecione um worker para ver os detalhes.", this));
    layout->addWidget(divisor, 1);

    connect(botaoAdicionar, &QPushButton::clicked, this, [this] {
        QString nome;
        if (dialogos::novoWorker(this, nome)) adicionar(nome);
    });
    aoClicar(botaoRemover, lista, [this](int id) {
        const QString pergunta = QString("Remover o worker #%1 e todas as suas impressoras? Os trabalhos em "
                                         "andamento voltam para a fila (sem contar como falha).").arg(id);
        if (dialogos::confirmar(this, "Remover worker", pergunta, "Remover")) remover(id);
    });
    aoClicar(botaoFalha, lista, [this](int id) { simularFalha(id); });
    aoClicar(botaoRecuperar, lista, [this](int id) { recuperar(id); });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        atualizarBotoes();
        atualizarDetalhes();
    });
    atualizarBotoes();
}

// [SO: TROCA DE MENSAGENS] Cada ação vira um comando para a thread Executor (ver Pagina::pedir).
int PaginaWorkers::adicionar(const QString& nome) {
    const std::string nomeDoNucleo = nome.toStdString();
    return pedir(nome.isEmpty() ? QString("Adicionar worker") : "Adicionar worker " + nome, [nomeDoNucleo](PrintFlow& sistema) {
        int id = sistema.adicionarWorker(nomeDoNucleo);
        return id > 0 ? ResultadoComando::sucesso(QString("worker #%1 adicionado (ONLINE)").arg(id))
                      : ResultadoComando::falha("o sistema não aceitou o worker");
    });
}

int PaginaWorkers::remover(int idWorker) {
    return pedir(QString("Remover worker #%1").arg(idWorker), QString("worker #%1 removido").arg(idWorker),
                 QString("worker #%1 não encontrado").arg(idWorker),
                 [=](PrintFlow& sistema) { return sistema.removerWorker(idWorker); });
}

int PaginaWorkers::simularFalha(int idWorker) {
    return pedir(QString("Simular falha do worker #%1").arg(idWorker),
                 QString("worker #%1 parou de responder").arg(idWorker), "worker inexistente ou já com falha",
                 [=](PrintFlow& sistema) { return sistema.simularFalhaDoWorker(idWorker); });
}

int PaginaWorkers::recuperar(int idWorker) {
    return pedir(QString("Recuperar worker #%1").arg(idWorker),
                 QString("worker #%1 voltou a responder").arg(idWorker), "worker inexistente ou sem falha simulada",
                 [=](PrintFlow& sistema) { return sistema.recuperarWorker(idWorker); });
}

const FotoWorker* PaginaWorkers::workerSelecionado() const {
    const int id = lista->chaveSelecionada().toInt();
    if (!ultimo || id <= 0) return nullptr;
    for (const FotoWorker& w : ultimo->foto.workers) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

void PaginaWorkers::atualizar(const PacoteDeEstado& pacote) {
    std::vector<LinhaDaTabela> linhas;
    for (const FotoWorker& w : pacote.foto.workers) {
        QStringList nomes;
        for (const FotoImpressora& i : w.impressoras) nomes << qtexto(i.nome);
        QColor corDoAtraso = w.atrasoDoHeartbeat > pacote.configuracao.limiteDegradado ? tema::LARANJA : QColor();
        linhas.push_back({QString::number(w.id),
                          {celulaInteiro(w.id),
                           celulaTexto(qtexto(w.nome), QColor(), true),
                           celulaTexto(nomeDoEstado(w.estado), tema::corDoWorker(w.estado)),
                           celulaNumero(w.atrasoDoHeartbeat, "há " + qsegundos(w.atrasoDoHeartbeat), corDoAtraso),
                           celulaNumero(w.capacidade, qdecimal(w.capacidade) + " pág/s"),
                           celulaTexto(nomes.isEmpty() ? QString("(nenhuma)") : QString("%1: %2").arg(nomes.size()).arg(nomes.join(", "))),
                           celulaInteiro(w.trabalhosAtivos),
                           celulaTexto(w.falhaSimulada ? "SIM" : "não", w.falhaSimulada ? tema::VERMELHO : tema::TEXTO_FRACO)}});
    }
    lista->atualizar(std::move(linhas));
    atualizarBotoes();
    atualizarDetalhes();
}

void PaginaWorkers::atualizarBotoes() {
    const bool ativa = simulacaoAtiva();
    const FotoWorker* w = workerSelecionado();
    botaoAdicionar->setEnabled(ativa);
    botaoRemover->setEnabled(ativa && w != nullptr);
    botaoFalha->setEnabled(ativa && w != nullptr && !w->falhaSimulada);
    botaoRecuperar->setEnabled(ativa && w != nullptr && w->falhaSimulada);
}

void PaginaWorkers::atualizarDetalhes() {
    const FotoWorker* w = workerSelecionado();
    if (w == nullptr) {
        detalhes->mostrarVazio();
        return;
    }
    detalhes->definirCabecalho(QString("#%1  %2").arg(w->id).arg(qtexto(w->nome)), nomeDoEstado(w->estado),
                               tema::corDoWorker(w->estado));

    int degradacoes = 0;
    int quedas = 0;
    int recuperacoes = 0;
    for (const Evento& evento : historico->eventos()) {
        if (evento.origem != w->nome) continue;
        if (evento.tipo == TipoEvento::WORKER_DEGRADADO) degradacoes++;
        if (evento.tipo == TipoEvento::WORKER_OFFLINE) quedas++;
        if (evento.tipo == TipoEvento::WORKER_RECUPERADO) recuperacoes++;
    }
    QStringList impressoras;
    for (const FotoImpressora& i : w->impressoras) {
        impressoras << QString("#%1 %2 (%3)").arg(i.id).arg(qtexto(i.nome)).arg(nomeDoEstado(i.estado));
    }
    const Configuracao& c = ultimo->configuracao;
    detalhes->definirCampos({
        {"Situação", explicacaoDoEstado(w->estado, c.heartbeatsParaRecuperar)},
        {"Último heartbeat", "há " + qsegundos(w->atrasoDoHeartbeat) +
                                 QString("  (DEGRADED após %1, OFFLINE após %2)").arg(qsegundos(c.limiteDegradado), qsegundos(c.timeoutOffline))},
        {"Falha simulada", w->falhaSimulada ? "sim: não manda heartbeat nem confirma páginas" : "não"},
        {"Capacidade", qdecimal(w->capacidade) + " pág/s (soma das velocidades)"},
        {"Impressoras", impressoras.isEmpty() ? QString("nenhuma") : impressoras.join("\n")},
        {"Trabalhos ativos", QString::number(w->trabalhosAtivos)},
        {"Histórico", QString("%1 degradação(ões) · %2 queda(s) · %3 recuperação(ões)").arg(degradacoes).arg(quedas).arg(recuperacoes)},
    });
    detalhes->definirEventos(
        historico->eventosRecentes(40, [&](const Evento& evento) { return evento.origem == w->nome; }));
}
