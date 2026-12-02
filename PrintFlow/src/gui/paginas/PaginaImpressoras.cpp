// =====================================================================================================
// ARQUIVO: PaginaImpressoras.cpp
//
// O QUE É: a página "Impressoras" (ver o .hpp para os conceitos de SO).
// Roteiro igual ao de todas as páginas:
//   construtor  -> cria botões, tabela e painel de detalhes e liga os cliques;
//   atualizar() -> a cada foto, refaz as linhas da tabela, habilita/desabilita botões e redesenha os
//                  detalhes da impressora selecionada;
//   ações       -> cada botão chama pedir(...), que vira uma MENSAGEM para a thread Executor.
// =====================================================================================================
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
    botaoAdicionar = criarBotao("Adicionar impressora", "primario", this);
    botaoFalha = criarBotao("Simular falha", "", this);
    botaoReparar = criarBotao("Reparar", "", this);
    botaoGraciosa = criarBotao("Remover (graciosa)", "", this);
    botaoRemover = criarBotao("Remover", "perigo", this);

    auto* barra = criarBarra({botaoAdicionar, botaoFalha, botaoReparar, botaoGraciosa, botaoRemover});
    barra->addStretch();

    lista = new Tabela({"ID", "Nome", "Worker", "Velocidade", "Estado", "Trabalho atual", "Progresso", "Páginas",
                        "Concluídos", "Interrupções", "Utilização", "Comunicação"},
                       this);
    lista->definirMensagemVazia("Nenhuma impressora. Use \"Adicionar impressora\" ou o botão Demo.");
    lista->definirColunas({40, 96, 80, 80, 108, 160, 72, 64, 80, 90, 76, 110}, 5);

    detalhes = new PainelDetalhes(this);
    graficoDeUtilizacao = new GraficoLinha("Utilização ao longo do tempo", "%", detalhes);
    graficoDeUtilizacao->fixarMaximoY(100.0);
    detalhes->areaExtra()->addWidget(graficoDeUtilizacao);

    auto* divisor = criarDivisor(Qt::Horizontal, lista, detalhes);
    divisor->setSizes({880, 340});

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Remover: interrompe na hora; o trabalho volta à fila com as páginas que faltam.   "
        "Graciosa: termina o trabalho atual e depois sai.   "
        "Simular falha: \"atolamento\"; interrompe e conta como falha (limite da DLQ).   "
        "Selecione uma impressora para ver os detalhes.", this));
    layout->addWidget(divisor, 1);

    connect(botaoAdicionar, &QPushButton::clicked, this, [this] {
        if (!ultimo) return;
        dialogos::DadosDaImpressora dados;
        dados.nome = QString("Imp-%1").arg(ultimo->metricas.impressorasAtivas + 1);
        if (dialogos::novaImpressora(this, *ultimo, dados)) adicionar(dados.nome, dados.velocidade, dados.idWorker);
    });
    aoClicar(botaoRemover, lista, [this](int id) {
        const QString pergunta = QString("Remover a impressora #%1 agora? Se ela estiver imprimindo, o trabalho "
                                         "é interrompido e volta para a fila com as páginas que faltam.").arg(id);
        if (dialogos::confirmar(this, "Remover impressora", pergunta, "Remover")) remover(id, false);
    });
    aoClicar(botaoGraciosa, lista, [this](int id) { remover(id, true); });
    aoClicar(botaoFalha, lista, [this](int id) { simularFalha(id); });
    aoClicar(botaoReparar, lista, [this](int id) { reparar(id); });
    connect(lista, &Tabela::selecaoMudou, this, [this] {
        atualizarBotoes();
        atualizarDetalhes();
    });
    atualizarBotoes();
}

// [SO: TROCA DE MENSAGENS] As quatro ações abaixo montam uma lambda e a enviam pela ponte. A lambda só
// RODA depois, na thread Executor; por isso leva CÓPIAS dos valores ([=] ou a lista de captura).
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
    return pedir(QString("Remover impressora #%1%2").arg(idImpressora).arg(graciosa ? " (graciosa)" : ""),
                 QString("impressora #%1 removida").arg(idImpressora),
                 QString("impressora #%1 não encontrada").arg(idImpressora),
                 [=](PrintFlow& sistema) { return sistema.removerImpressora(idImpressora, graciosa); });
}

int PaginaImpressoras::simularFalha(int idImpressora) {
    return pedir(QString("Simular falha na impressora #%1").arg(idImpressora),
                 QString("impressora #%1 ficou COM_FALHA").arg(idImpressora),
                 QString("impressora #%1 não encontrada").arg(idImpressora),
                 [=](PrintFlow& sistema) { return sistema.falharImpressora(idImpressora); });
}

int PaginaImpressoras::reparar(int idImpressora) {
    return pedir(QString("Reparar impressora #%1").arg(idImpressora),
                 QString("impressora #%1 voltou a DISPONIVEL").arg(idImpressora),
                 "a impressora não está COM_FALHA (ou não existe)",
                 [=](PrintFlow& sistema) { return sistema.repararImpressora(idImpressora); });
}

const FotoImpressora* PaginaImpressoras::impressoraSelecionada(const FotoWorker** worker) const {
    const int id = lista->chaveSelecionada().toInt();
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

void PaginaImpressoras::atualizar(const PacoteDeEstado& pacote) {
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
                              {celulaInteiro(i.id),
                               celulaTexto(qtexto(i.nome), QColor(), true),
                               celulaTexto(qtexto(worker.nome), tema::corDoWorker(worker.estado)),
                               celulaNumero(i.velocidade, qdecimal(i.velocidade) + " pág/s"),
                               celulaTexto(nomeDoEstado(i.estado), tema::corDaImpressora(i.estado)),
                               celulaTexto(trabalho),
                               celulaNumero(fracao, progresso),
                               celulaInteiro(i.paginasImpressas),
                               celulaInteiro(i.trabalhosConcluidos),
                               celulaInteiro(i.interrupcoes, i.interrupcoes > 0 ? tema::LARANJA : QColor()),
                               celulaNumero(i.utilizacao, qporcento(i.utilizacao)),
                               celulaTexto(i.comunicacaoOk ? "ok" : "sem comunicação",
                                           i.comunicacaoOk ? tema::TEXTO_FRACO : tema::VERMELHO)}});
        }
    }
    lista->atualizar(std::move(linhas));
    atualizarBotoes();
    atualizarDetalhes();
}

// Os botões só ficam ativos quando a ação faz sentido para o ESTADO atual da impressora selecionada
// (ex.: "Reparar" só com COM_FALHA).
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

    // [C++] "const auto& [tempo, valor]" desmonta cada par em duas variáveis (≈ desconstrução de tupla do C#).
    SerieDoGrafico serie{"utilização", tema::AZUL, {}};
    for (const auto& [tempo, valor] : historico->utilizacaoDaImpressora(i->id)) {
        serie.pontos.emplace_back(tempo, valor * 100.0);
    }
    graficoDeUtilizacao->definirSeries({serie});

    const std::string nome = "Impressora " + i->nome;
    detalhes->definirEventos(historico->eventosRecentes(40, [&](const Evento& evento) {
        return evento.origem == nome || evento.mensagem.find(nome) != std::string::npos;
    }));
}
