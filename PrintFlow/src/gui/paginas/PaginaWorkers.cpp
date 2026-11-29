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
}  // namespace

PaginaWorkers::PaginaWorkers(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoAdicionar = criarBotao("+  Adicionar worker", "primario", this);
    botaoRemover = criarBotao("Remover", "perigo", this);
    botaoFalha = criarBotao("Simular falha", "", this);
    botaoRecuperar = criarBotao("Recuperar", "", this);
    auto* barra = new QHBoxLayout();
    barra->setSpacing(8);
    for (QPushButton* botao : {botaoAdicionar, botaoRemover, botaoFalha, botaoRecuperar}) barra->addWidget(botao);
    barra->addStretch();

    lista = new Tabela({"ID", "Nome", "Estado", "Heartbeat", "Capacidade", "Impressoras", "Trabalhos ativos", "Falha simulada"}, this);
    lista->definirMensagemVazia("Nenhum worker.");
    const int larguras[] = {40, 110, 104, 96, 96, 200, 116, 110};
    for (int i = 0; i < 8; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(5);  // "Impressoras"

    detalhes = new PainelDetalhes("Selecione um worker para ver os detalhes.", this);

    auto* divisor = new QSplitter(Qt::Horizontal, this);
    divisor->addWidget(lista);
    divisor->addWidget(detalhes);
    divisor->setStretchFactor(0, 3);
    divisor->setStretchFactor(1, 1);
    divisor->setSizes({840, 380});
    divisor->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Simular falha: o worker para de mandar heartbeat e suas impressoras param de confirmar páginas. "
        "O verificador de saúde percebe pelo atraso: ONLINE → DEGRADED → OFFLINE (trabalhos voltam à fila). "
        "Recuperar: os heartbeats voltam → RECOVERING → ONLINE.", this));
    layout->addWidget(divisor, 1);

    connect(botaoAdicionar, &QPushButton::clicked, this, [this] {
        QString nome;
        if (dialogos::novoWorker(this, nome)) adicionar(nome);
    });
    connect(botaoRemover, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0 && dialogos::confirmar(this, "Remover worker",
                                          QString("Remover o worker #%1 e todas as suas impressoras? Os trabalhos em "
                                                  "andamento voltam para a fila (sem contar como falha).").arg(id),
                                          "Remover")) {
            remover(id);
        }
    });
    connect(botaoFalha, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0) simularFalha(id);
    });
    connect(botaoRecuperar, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0) recuperar(id);
    });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        atualizarBotoes();
        atualizarDetalhes();
    });
    atualizarBotoes();
}

// =============================================================================
// Ações
// =============================================================================
int PaginaWorkers::adicionar(const QString& nome) {
    const std::string nomeDoNucleo = nome.toStdString();
    return pedir(nome.isEmpty() ? QString("Adicionar worker") : "Adicionar worker " + nome, [nomeDoNucleo](PrintFlow& sistema) {
        int id = sistema.adicionarWorker(nomeDoNucleo);
        return id > 0 ? ResultadoComando::sucesso(QString("worker #%1 adicionado (ONLINE)").arg(id))
                      : ResultadoComando::falha("o sistema não aceitou o worker");
    });
}

int PaginaWorkers::remover(int idWorker) {
    return pedir(QString("Remover worker #%1").arg(idWorker), [idWorker](PrintFlow& sistema) {
        return sistema.removerWorker(idWorker) ? ResultadoComando::sucesso(QString("worker #%1 removido").arg(idWorker))
                                               : ResultadoComando::falha(QString("worker #%1 não encontrado").arg(idWorker));
    });
}

int PaginaWorkers::simularFalha(int idWorker) {
    return pedir(QString("Simular falha do worker #%1").arg(idWorker), [idWorker](PrintFlow& sistema) {
        return sistema.simularFalhaDoWorker(idWorker)
                   ? ResultadoComando::sucesso(QString("worker #%1 parou de responder").arg(idWorker))
                   : ResultadoComando::falha("worker inexistente ou já com falha");
    });
}

int PaginaWorkers::recuperar(int idWorker) {
    return pedir(QString("Recuperar worker #%1").arg(idWorker), [idWorker](PrintFlow& sistema) {
        return sistema.recuperarWorker(idWorker)
                   ? ResultadoComando::sucesso(QString("worker #%1 voltou a responder").arg(idWorker))
                   : ResultadoComando::falha("worker inexistente ou sem falha simulada");
    });
}

// =============================================================================
// Desenho
// =============================================================================
int PaginaWorkers::idSelecionado() const {
    return lista->chaveSelecionada().toInt();
}

const FotoWorker* PaginaWorkers::workerSelecionado() const {
    int id = idSelecionado();
    if (!ultimo || id <= 0) return nullptr;
    for (const FotoWorker& w : ultimo->foto.workers) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

void PaginaWorkers::atualizar(const PacoteDeEstado& pacote, const Historico& h) {
    historico = &h;
    std::vector<LinhaDaTabela> linhas;
    for (const FotoWorker& w : pacote.foto.workers) {
        QStringList nomes;
        for (const FotoImpressora& i : w.impressoras) nomes << qtexto(i.nome);
        QColor corDoAtraso = w.atrasoDoHeartbeat > pacote.configuracao.limiteDegradado ? tema::LARANJA : QColor();
        linhas.push_back({QString::number(w.id),
                          {celulaNumero(w.id, QString::number(w.id)),
                           celulaTexto(qtexto(w.nome), QColor(), true),
                           celulaTexto(nomeDoEstado(w.estado), tema::corDoWorker(w.estado), true),
                           celulaNumero(w.atrasoDoHeartbeat, "há " + qsegundos(w.atrasoDoHeartbeat), corDoAtraso),
                           celulaNumero(w.capacidade, qdecimal(w.capacidade) + " pág/s"),
                           celulaTexto(nomes.isEmpty() ? QString("(nenhuma)") : QString("%1: %2").arg(nomes.size()).arg(nomes.join(", "))),
                           celulaNumero(w.trabalhosAtivos, QString::number(w.trabalhosAtivos)),
                           celulaTexto(w.falhaSimulada ? "SIM" : "não", w.falhaSimulada ? tema::VERMELHO : tema::TEXTO_FRACO,
                                       w.falhaSimulada)}});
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
    if (w == nullptr || !ultimo) {
        detalhes->mostrarVazio();
        return;
    }
    detalhes->definirCabecalho(QString("#%1  %2").arg(w->id).arg(qtexto(w->nome)), nomeDoEstado(w->estado),
                               tema::corDoWorker(w->estado));

    // Histórico do worker: contado a partir dos EVENTOS reais guardados pela GUI.
    int degradacoes = 0, quedas = 0, recuperacoes = 0;
    std::vector<Evento> relacionados;
    if (historico != nullptr) {
        const auto& eventos = historico->eventos();
        for (auto it = eventos.rbegin(); it != eventos.rend(); ++it) {
            if (it->origem != w->nome) continue;
            if (it->tipo == TipoEvento::WORKER_DEGRADADO) degradacoes++;
            if (it->tipo == TipoEvento::WORKER_OFFLINE) quedas++;
            if (it->tipo == TipoEvento::WORKER_RECUPERADO) recuperacoes++;
            if (relacionados.size() < 40) relacionados.push_back(*it);
        }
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
    detalhes->definirEventos(relacionados);
}
