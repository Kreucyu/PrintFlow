#include "gui/paginas/PaginaImpressoras.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/Graficos.hpp"
#include "gui/componentes/PainelDetalhes.hpp"
#include "gui/componentes/Tabela.hpp"
#include "gui/dialogos/Dialogos.hpp"

PaginaImpressoras::PaginaImpressoras(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoAdicionar = criarBotao("+  Adicionar impressora", "primario", this);
    botaoRemover = criarBotao("Remover", "perigo", this);
    botaoGraciosa = criarBotao("Remover (graciosa)", "", this);
    botaoFalha = criarBotao("Simular falha", "", this);
    botaoReparar = criarBotao("Reparar", "", this);

    auto* barra = new QHBoxLayout();
    barra->setSpacing(8);
    for (QPushButton* botao : {botaoAdicionar, botaoRemover, botaoGraciosa, botaoFalha, botaoReparar}) barra->addWidget(botao);
    barra->addStretch();

    lista = new Tabela({"ID", "Nome", "Worker", "Velocidade", "Estado", "Trabalho atual", "Progresso", "Páginas",
                        "Concluídos", "Interrupções", "Utilização", "Comunicação"},
                       this);
    lista->definirMensagemVazia("Nenhuma impressora. Use \"Adicionar impressora\" ou o botão Demo.");
    const int larguras[] = {40, 100, 80, 84, 120, 170, 74, 64, 80, 90, 76, 110};
    for (int i = 0; i < 12; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(5);  // "Trabalho atual" ocupa o espaço que sobrar

    detalhes = new PainelDetalhes("Selecione uma impressora para ver os detalhes.", this);
    graficoDeUtilizacao = new GraficoLinha("Utilização ao longo do tempo", "%", detalhes);
    graficoDeUtilizacao->setMinimumHeight(170);
    graficoDeUtilizacao->fixarMaximoY(100.0);
    detalhes->areaExtra()->addWidget(graficoDeUtilizacao);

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
        "Remover: interrompe na hora; o trabalho volta à fila com as páginas que faltam.   "
        "Graciosa: termina o trabalho atual e depois sai.   "
        "Simular falha: \"atolamento\"; interrompe e conta como falha (limite da DLQ).", this));
    layout->addWidget(divisor, 1);

    // ----- Botões: abrem diálogos/confirmações e chamam as ações ---------------------
    connect(botaoAdicionar, &QPushButton::clicked, this, [this] {
        if (!ultimo) return;
        dialogos::DadosDaImpressora dados;
        dados.nome = QString("Imp-%1").arg(ultimo->metricas.impressorasAtivas + 1);
        if (dialogos::novaImpressora(this, *ultimo, dados)) adicionar(dados.nome, dados.velocidade, dados.idWorker);
    });
    connect(botaoRemover, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0 && dialogos::confirmar(this, "Remover impressora",
                                          QString("Remover a impressora #%1 agora? Se ela estiver imprimindo, o trabalho "
                                                  "é interrompido e volta para a fila com as páginas que faltam.").arg(id),
                                          "Remover")) {
            remover(id, false);
        }
    });
    connect(botaoGraciosa, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0) remover(id, true);
    });
    connect(botaoFalha, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0) simularFalha(id);
    });
    connect(botaoReparar, &QPushButton::clicked, this, [this] {
        int id = idSelecionado();
        if (id > 0) reparar(id);
    });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        atualizarBotoes();
        atualizarDetalhes();
    });
    atualizarBotoes();
}

// =============================================================================
// Ações: cada uma vira UM comando na fila do Executor
// =============================================================================
int PaginaImpressoras::adicionar(const QString& nome, double velocidade, int idWorker) {
    const std::string nomeDoNucleo = nome.toStdString();
    return pedir(QString("Adicionar impressora %1 (%2 pág/s)").arg(nome, qdecimal(velocidade)),
                 [nomeDoNucleo, velocidade, idWorker](PrintFlow& sistema) {
                     int id = sistema.adicionarImpressora(nomeDoNucleo, velocidade, idWorker);
                     return id > 0 ? ResultadoComando::sucesso(QString("impressora #%1 adicionada").arg(id))
                                   : ResultadoComando::falha("o worker não existe mais");
                 });
}

int PaginaImpressoras::remover(int idImpressora, bool graciosa) {
    QString descricao = QString("Remover impressora #%1%2").arg(idImpressora).arg(graciosa ? " (graciosa)" : "");
    return pedir(descricao, [idImpressora, graciosa](PrintFlow& sistema) {
        return sistema.removerImpressora(idImpressora, graciosa)
                   ? ResultadoComando::sucesso(QString("impressora #%1 removida").arg(idImpressora))
                   : ResultadoComando::falha(QString("impressora #%1 não encontrada").arg(idImpressora));
    });
}

int PaginaImpressoras::simularFalha(int idImpressora) {
    return pedir(QString("Simular falha na impressora #%1").arg(idImpressora), [idImpressora](PrintFlow& sistema) {
        return sistema.falharImpressora(idImpressora)
                   ? ResultadoComando::sucesso(QString("impressora #%1 ficou COM_FALHA").arg(idImpressora))
                   : ResultadoComando::falha(QString("impressora #%1 não encontrada").arg(idImpressora));
    });
}

int PaginaImpressoras::reparar(int idImpressora) {
    return pedir(QString("Reparar impressora #%1").arg(idImpressora), [idImpressora](PrintFlow& sistema) {
        return sistema.repararImpressora(idImpressora)
                   ? ResultadoComando::sucesso(QString("impressora #%1 voltou a DISPONIVEL").arg(idImpressora))
                   : ResultadoComando::falha("a impressora não está COM_FALHA (ou não existe)");
    });
}

// =============================================================================
// Desenho
// =============================================================================
int PaginaImpressoras::idSelecionado() const {
    return lista->chaveSelecionada().toInt();
}

const FotoImpressora* PaginaImpressoras::impressoraSelecionada(const FotoWorker** worker) const {
    int id = idSelecionado();
    if (!ultimo || id <= 0) return nullptr;
    for (const FotoWorker& w : ultimo->foto.workers) {
        for (const FotoImpressora& impressora : w.impressoras) {
            if (impressora.id == id) {
                if (worker != nullptr) *worker = &w;
                return &impressora;
            }
        }
    }
    return nullptr;
}

void PaginaImpressoras::atualizar(const PacoteDeEstado& pacote, const Historico& h) {
    historico = &h;
    std::vector<LinhaDaTabela> linhas;
    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& i : worker.impressoras) {
            QString trabalho = "—";
            QString progresso = "—";
            double fracao = 0.0;
            if (i.trabalho.has_value()) {
                trabalho = qtrabalho(i.trabalho->id) + "  " + qtexto(i.trabalho->nomeArquivo);
                fracao = i.trabalho->totalPaginas > 0
                             ? static_cast<double>(i.trabalho->paginasImpressas()) / i.trabalho->totalPaginas
                             : 0.0;
                progresso = QString("%1/%2").arg(i.trabalho->paginasImpressas()).arg(i.trabalho->totalPaginas);
            }
            linhas.push_back({QString::number(i.id),
                              {celulaNumero(i.id, QString::number(i.id)),
                               celulaTexto(qtexto(i.nome), QColor(), true),
                               celulaTexto(qtexto(worker.nome), tema::corDoWorker(worker.estado)),
                               celulaNumero(i.velocidade, qdecimal(i.velocidade) + " pág/s"),
                               celulaTexto(nomeDoEstado(i.estado), tema::corDaImpressora(i.estado), true),
                               celulaTexto(trabalho),
                               celulaNumero(fracao, progresso),
                               celulaNumero(i.paginasImpressas, QString::number(i.paginasImpressas)),
                               celulaNumero(i.trabalhosConcluidos, QString::number(i.trabalhosConcluidos)),
                               celulaNumero(i.interrupcoes, QString::number(i.interrupcoes),
                                            i.interrupcoes > 0 ? tema::LARANJA : QColor()),
                               celulaNumero(i.utilizacao, qporcento(i.utilizacao)),
                               celulaTexto(i.comunicacaoOk ? "ok" : "sem comunicação",
                                           i.comunicacaoOk ? tema::TEXTO_FRACO : tema::VERMELHO)}});
        }
    }
    lista->atualizar(std::move(linhas));
    atualizarBotoes();
    atualizarDetalhes();
}

void PaginaImpressoras::atualizarBotoes() {
    const bool ativa = simulacaoAtiva();
    const FotoImpressora* selecionada = impressoraSelecionada();
    botaoAdicionar->setEnabled(ativa && !ultimo->foto.workers.empty());
    botaoRemover->setEnabled(ativa && selecionada != nullptr);
    botaoGraciosa->setEnabled(ativa && selecionada != nullptr);
    botaoFalha->setEnabled(ativa && selecionada != nullptr && selecionada->estado != EstadoImpressora::COM_FALHA &&
                           selecionada->estado != EstadoImpressora::ENCERRANDO);
    botaoReparar->setEnabled(ativa && selecionada != nullptr && selecionada->estado == EstadoImpressora::COM_FALHA);
}

void PaginaImpressoras::atualizarDetalhes() {
    const FotoWorker* worker = nullptr;
    const FotoImpressora* i = impressoraSelecionada(&worker);
    if (i == nullptr || worker == nullptr) {
        detalhes->mostrarVazio();
        return;
    }
    detalhes->definirCabecalho(QString("#%1  %2").arg(i->id).arg(qtexto(i->nome)), nomeDoEstado(i->estado),
                               tema::corDaImpressora(i->estado));
    QString trabalho = "nenhum";
    if (i->trabalho.has_value()) {
        const TrabalhoImpressao& t = *i->trabalho;
        trabalho = QString("%1 '%2' (%3) · %4/%5 páginas")
                       .arg(qtrabalho(t.id), qtexto(t.nomeArquivo), qtexto(t.nomeProcesso))
                       .arg(t.paginasImpressas())
                       .arg(t.totalPaginas);
    }
    detalhes->definirCampos({
        {"Worker", QString("#%1 %2 (%3)").arg(worker->id).arg(qtexto(worker->nome)).arg(nomeDoEstado(worker->estado))},
        {"Velocidade", qdecimal(i->velocidade) + " pág/s  (" + qdecimal(1.0 / i->velocidade, 2) + " s por página)"},
        {"Trabalho atual", trabalho},
        {"Páginas confirmadas", QString::number(i->paginasImpressas)},
        {"Trabalhos concluídos", QString::number(i->trabalhosConcluidos)},
        {"Interrupções", QString::number(i->interrupcoes)},
        {"Utilização", qporcento(i->utilizacao)},
        {"Comunicação", i->comunicacaoOk ? "ok" : "sem comunicação (worker não responde): páginas não são confirmadas"},
    });

    // Histórico de utilização desta impressora (amostras da GUI).
    SerieDoGrafico serie{"utilização", tema::AZUL, {}, true};
    if (historico != nullptr) {
        if (const auto* pontos = historico->utilizacaoDaImpressora(i->id)) {
            for (const auto& [tempo, valor] : *pontos) serie.pontos.emplace_back(tempo, valor * 100.0);
        }
    }
    graficoDeUtilizacao->definirSeries({serie});

    // Eventos desta impressora (os mais recentes primeiro).
    std::vector<Evento> relacionados;
    if (historico != nullptr) {
        const std::string marca = "Impressora " + i->nome;
        const auto& eventos = historico->eventos();
        for (auto it = eventos.rbegin(); it != eventos.rend() && relacionados.size() < 40; ++it) {
            if (it->origem == marca || it->mensagem.find(marca) != std::string::npos) relacionados.push_back(*it);
        }
    }
    detalhes->definirEventos(relacionados);
}
