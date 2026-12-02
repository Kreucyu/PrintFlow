// =====================================================================================================
// ARQUIVO: PaginaDashboard.cpp
//
// O QUE É: a montagem e a atualização do Dashboard. Só LÊ a foto e as métricas; não tem comandos.
//
// CONCEITOS DE SO:
//   [SO: OBSERVABILIDADE] / [SO: ESCALONAMENTO] os números que avaliam o sistema:
//     - Throughput (vazão): trabalhos concluídos por minuto simulado;
//     - Espera média: tempo que um trabalho passa em PRONTO na fila;
//     - Retorno médio (turnaround): da chegada até a conclusão;
//     - Utilização: fração do tempo em que as impressoras estiveram imprimindo.
//   [SO: SEMÁFORO] "Ocupação do spool" = vagas do semáforo "vagas" em uso / capacidade.
//   [SO: BACKPRESSURE] "Rejeitados" = pedidos recusados porque o spool estava cheio.
//   [SO: TOLERÂNCIA A FALHAS] a "saúde" resume: OPERANDO, DEGRADADO (algo falhou, mas funciona) ou
//   OFFLINE (nenhuma impressora utilizável; os trabalhos esperam na fila sem se perder).
// =====================================================================================================
#include "gui/paginas/PaginaDashboard.hpp"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/Graficos.hpp"
#include "gui/componentes/ListaDeNumeros.hpp"

PaginaDashboard::PaginaDashboard(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    auto* conteudo = new QWidget();
    auto* layout = new QVBoxLayout(conteudo);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(12);

    auto* painelSaude = criarPainel(conteudo);
    textoSaude = new QLabel("—", painelSaude);
    textoSaude->setObjectName("TituloDeSecao");
    motivoDaSaude = new QLabel(painelSaude);
    motivoDaSaude->setWordWrap(true);
    auto* linhaSaude = new QHBoxLayout(painelSaude);
    linhaSaude->setContentsMargins(16, 10, 16, 10);
    linhaSaude->setSpacing(10);
    linhaSaude->addWidget(criarTituloDeSecao("Saúde do sistema:", painelSaude));
    linhaSaude->addWidget(textoSaude);
    linhaSaude->addSpacing(6);
    linhaSaude->addWidget(motivoDaSaude, 1);
    layout->addWidget(painelSaude);

    layout->addWidget(
        criarPainelDeCartoes({"Ocupação do spool", "Concluídos", "Throughput", "Espera média"}, indicadores, conteudo));

    graficos = new QWidget(conteudo);
    graficoFila = new GraficoLinha("Fila e trabalhos pendentes", QString(), graficos);
    graficoConcluidos = new GraficoLinha("Trabalhos concluídos", QString(), graficos);
    auto* linhaGraficos = new QHBoxLayout(graficos);
    linhaGraficos->setContentsMargins(0, 0, 0, 0);
    linhaGraficos->setSpacing(12);
    linhaGraficos->addWidget(graficoFila, 1);
    linhaGraficos->addWidget(graficoConcluidos, 1);
    layout->addWidget(graficos);

    avisoSemTrabalhos = criarPainel(conteudo);
    auto* layoutAviso = new QVBoxLayout(avisoSemTrabalhos);
    layoutAviso->setContentsMargins(16, 12, 16, 12);
    layoutAviso->addWidget(criarTextoFraco("Ainda não há trabalhos. Os gráficos aparecem quando o primeiro trabalho chegar "
                                           "ao spool: use o botão Demo ou Trabalhos > Novo processo.",
                                           avisoSemTrabalhos));
    layout->addWidget(avisoSemTrabalhos);

    auto* painelOutros = criarPainel(conteudo);
    auto* layoutOutros = new QVBoxLayout(painelOutros);
    layoutOutros->setContentsMargins(16, 12, 16, 14);
    layoutOutros->setSpacing(10);
    layoutOutros->addWidget(criarTituloDeSecao("Outros números", painelOutros));
    outrosNumeros = new ListaDeNumeros({"Recebidos", "Rejeitados", "Na DLQ", "Retorno médio", "Pico da fila",
                                        "Páginas impressas", "Utilização média", "Workers", "Impressoras"},
                                       2, painelOutros);
    layoutOutros->addWidget(outrosNumeros);
    layout->addWidget(painelOutros);

    botaoMaisGraficos = criarBotao(QString(), "", conteudo);
    botaoMaisGraficos->setCheckable(true);
    layout->addWidget(botaoMaisGraficos, 0, Qt::AlignLeft);

    maisGraficos = new QWidget(conteudo);
    graficoThroughput = new GraficoLinha("Throughput (trabalhos por minuto simulado)", QString(), maisGraficos);
    graficoEstados = new GraficoRosca("Estados dos trabalhos", maisGraficos);
    graficoUtilizacao = new GraficoBarras("Utilização por impressora", maisGraficos);
    auto* gradeExtra = new QGridLayout(maisGraficos);
    gradeExtra->setContentsMargins(0, 0, 0, 0);
    gradeExtra->setSpacing(12);
    gradeExtra->addWidget(graficoThroughput, 0, 0);
    gradeExtra->addWidget(graficoEstados, 0, 1);
    gradeExtra->addWidget(graficoUtilizacao, 1, 0, 1, 2);
    gradeExtra->setColumnStretch(0, 1);
    gradeExtra->setColumnStretch(1, 1);
    layout->addWidget(maisGraficos);
    layout->addStretch();

    connect(botaoMaisGraficos, &QPushButton::toggled, this, &PaginaDashboard::mostrarMaisGraficos);
    mostrarMaisGraficos(false);

    auto* rolagem = new QScrollArea(this);
    rolagem->setWidgetResizable(true);
    rolagem->setWidget(conteudo);
    rolagem->setFrameShape(QFrame::NoFrame);
    auto* externo = new QVBoxLayout(this);
    externo->setContentsMargins(0, 0, 0, 0);
    externo->addWidget(rolagem);
}

QString PaginaDashboard::valor(Indicador indicador) const {
    return indicadores[static_cast<size_t>(indicador)]->valor();
}

QString PaginaDashboard::valor(OutroNumero numero) const {
    return outrosNumeros->valor(numero);
}

QString PaginaDashboard::textoDaSaude() const {
    return textoSaude->text();
}

bool PaginaDashboard::graficosVisiveis() const {
    return graficos->isVisibleTo(this);
}

void PaginaDashboard::mostrarMaisGraficos(bool mostrar) {
    botaoMaisGraficos->setChecked(mostrar);
    maisGraficos->setVisible(mostrar);
    botaoMaisGraficos->setText(mostrar ? "Ocultar os gráficos extras"
                                       : "Mostrar mais gráficos (throughput, estados, utilização)");
}

// A cada foto: 1) texto da saúde e o motivo; 2) os 4 indicadores; 3) "outros números";
// 4) gráficos ao longo do tempo (vindos do Historico); 5) rosca dos estados e barras de utilização.
void PaginaDashboard::atualizar(const PacoteDeEstado& pacote) {
    const Metricas& m = pacote.metricas;

    QString motivo;
    if (pacote.simulacaoEncerrada) {
        motivo = "Simulação encerrada: todas as threads terminaram. Crie uma nova simulação para continuar.";
    } else if (m.saude == SaudeGeral::OFFLINE) {
        motivo = "Nenhuma impressora utilizável: os trabalhos aguardam na fila (nada é perdido).";
    } else if (m.saude == SaudeGeral::DEGRADADO) {
        QStringList causas;
        if (m.workersIndisponiveis > 0) causas << QString("%1 worker(s) fora de ONLINE").arg(m.workersIndisponiveis);
        if (m.impressorasComFalha > 0) causas << QString("%1 impressora(s) com falha").arg(m.impressorasComFalha);
        if (m.naDLQ > 0) causas << QString("%1 trabalho(s) na DLQ").arg(m.naDLQ);
        motivo = "Funcionando, mas com problemas: " + causas.join(", ") + ".";
    } else {
        motivo = "Tudo funcionando normalmente.";
    }
    textoSaude->setText(pacote.simulacaoEncerrada ? "ENCERRADA" : nomeDaSaude(m.saude));
    tema::colorirTexto(textoSaude, pacote.simulacaoEncerrada ? tema::CINZA : tema::corDaSaude(m.saude));
    motivoDaSaude->setText(motivo);

    // [C++] lambda guardada numa variável local, usada como função auxiliar (≈ Function<Long,String>).
    auto inteiro = [](long long valor) { return QString::number(valor); };
    const double ocupacao = m.capacidade > 0 ? static_cast<double>(m.pendentes) / m.capacidade : 0.0;
    const QColor corOcupacao = ocupacao >= 0.9 ? tema::VERMELHO : ocupacao >= 0.7 ? tema::AMARELO : QColor();
    indicadores[OCUPACAO]->definir(QString("%1 / %2").arg(m.pendentes).arg(m.capacidade),
                                   QString("%1 ocupado · %2 na fila").arg(qporcento(ocupacao)).arg(m.tamanhoDaFila),
                                   corOcupacao);
    const double fracaoConcluida = m.recebidos > 0 ? static_cast<double>(m.concluidos) / static_cast<double>(m.recebidos) : 0.0;
    indicadores[CONCLUIDOS]->definir(inteiro(m.concluidos), qporcento(fracaoConcluida) + " dos recebidos");
    indicadores[THROUGHPUT]->definir(qdecimal(m.throughputPorMinuto), "trabalhos / min (simulado)");
    indicadores[ESPERA]->definir(qsegundos(m.tempos.esperaMedia), "tempo em PRONTO na fila");

    outrosNumeros->definir(RECEBIDOS, inteiro(m.recebidos), "aceitos pelo spool");
    outrosNumeros->definir(REJEITADOS, inteiro(m.rejeitados), "spool cheio (backpressure)",
                           m.rejeitados > 0 ? tema::LARANJA : QColor());
    outrosNumeros->definir(NA_DLQ, inteiro(m.naDLQ),
                           pacote.configuracao.limiteDeFalhas > 0
                               ? QString("limite: %1 falha(s)").arg(pacote.configuracao.limiteDeFalhas)
                               : QString("sem limite de falhas"),
                           m.naDLQ > 0 ? tema::VERMELHO : QColor());
    outrosNumeros->definir(RETORNO, qsegundos(m.tempos.retornoMedio), "da chegada à conclusão");
    outrosNumeros->definir(PICO_DA_FILA, inteiro(m.picoDaFila), "maior fila já vista");
    outrosNumeros->definir(PAGINAS, inteiro(m.paginasImpressas), "confirmadas pelas impressoras");
    outrosNumeros->definir(UTILIZACAO, qporcento(m.utilizacaoMedia), "média das impressoras ativas");
    outrosNumeros->definir(WORKERS, QString("%1 / %2").arg(m.workersOnline).arg(m.workersTotal),
                           QString("online · %1 indisponível(is)").arg(m.workersIndisponiveis));
    outrosNumeros->definir(IMPRESSORAS, inteiro(m.impressorasAtivas),
                           QString("%1 disponível(is) · %2 ocupada(s) · %3 com falha")
                               .arg(m.impressorasLivres)
                               .arg(m.impressorasOcupadas)
                               .arg(m.impressorasComFalha));

    const bool temTrabalhos = m.recebidos > 0;
    graficos->setVisible(temTrabalhos);
    avisoSemTrabalhos->setVisible(!temTrabalhos);

    SerieDoGrafico fila{"na fila", tema::AZUL, {}};
    SerieDoGrafico pendentes{"pendentes (fila + imprimindo)", tema::TEXTO_FRACO, {}};
    SerieDoGrafico concluidos{"concluídos", tema::AZUL, {}};
    SerieDoGrafico media{"média do núcleo", tema::AZUL, {}};
    SerieDoGrafico recente{"últimos 10 s", tema::TEXTO_FRACO, {}};
    if (temTrabalhos) {
        for (const Amostra& a : historico->amostras()) {
            fila.pontos.emplace_back(a.tempo, a.fila);
            pendentes.pontos.emplace_back(a.tempo, a.pendentes);
            concluidos.pontos.emplace_back(a.tempo, a.concluidos);
            media.pontos.emplace_back(a.tempo, a.throughputMedio);
            recente.pontos.emplace_back(a.tempo, a.taxaRecente);
        }
    }
    graficoFila->definirSeries({fila, pendentes});
    graficoConcluidos->definirSeries({concluidos});
    graficoThroughput->definirSeries({media, recente});

    const FotoSpooler& spool = pacote.foto.spooler;
    graficoEstados->definirFatias({
        {"PRONTO", static_cast<double>(spool.fila.size()), tema::corDoTrabalho(EstadoTrabalho::PRONTO)},
        {"IMPRIMINDO", static_cast<double>(m.emExecucao), tema::corDoTrabalho(EstadoTrabalho::IMPRIMINDO)},
        {"CONCLUÍDO", static_cast<double>(spool.concluidos.size()), tema::corDoTrabalho(EstadoTrabalho::CONCLUIDO)},
        {"FALHOU (DLQ)", static_cast<double>(spool.dlq.size()), tema::corDoTrabalho(EstadoTrabalho::FALHOU)},
    });

    std::vector<BarraDoGrafico> barras;
    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            barras.push_back({qtexto(impressora.nome) + "  (" + qdecimal(impressora.velocidade) + " pág/s)",
                              impressora.utilizacao, tema::corDaImpressora(impressora.estado), qporcento(impressora.utilizacao)});
        }
    }
    graficoUtilizacao->definirBarras(std::move(barras));
}
