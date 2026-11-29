#include "gui/paginas/PaginaDashboard.hpp"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/Graficos.hpp"

namespace {
enum IndiceDoCartao {
    RECEBIDOS, CONCLUIDOS, REJEITADOS, NA_DLQ, PAGINAS,
    ESPERA, RETORNO, THROUGHPUT, UTILIZACAO, OCUPACAO, TOTAL_DE_CARTOES
};
}

PaginaDashboard::PaginaDashboard(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    auto* conteudo = new QWidget();
    auto* layout = new QVBoxLayout(conteudo);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(14);

    // ----- Faixa de saúde --------------------------------------------------------
    auto* faixa = new QFrame(conteudo);
    faixa->setObjectName("Painel");
    pontoDaSaude = new QLabel("●", faixa);
    pontoDaSaude->setStyleSheet("font-size: 30pt;");
    textoSaude = new QLabel("—", faixa);
    textoSaude->setStyleSheet("font-size: 18pt; font-weight: 700;");
    detalheDaSaude = new QLabel(faixa);
    detalheDaSaude->setObjectName("TextoFraco");
    detalheDaSaude->setWordWrap(true);
    auto* textosSaude = new QVBoxLayout();
    textosSaude->setSpacing(2);
    auto* rotuloSaude = new QLabel("SAÚDE DO SISTEMA", faixa);
    rotuloSaude->setObjectName("TituloDoCartao");
    textosSaude->addWidget(rotuloSaude);
    textosSaude->addWidget(textoSaude);
    textosSaude->addWidget(detalheDaSaude);
    auto* layoutFaixa = new QHBoxLayout(faixa);
    layoutFaixa->setContentsMargins(18, 10, 18, 12);
    layoutFaixa->setSpacing(16);
    layoutFaixa->addWidget(pontoDaSaude);
    layoutFaixa->addLayout(textosSaude, 1);
    layout->addWidget(faixa);

    // ----- Cartões ---------------------------------------------------------------------
    const char* titulos[TOTAL_DE_CARTOES] = {"Recebidos", "Concluídos", "Rejeitados", "Na DLQ", "Páginas impressas",
                                             "Espera média", "Retorno médio", "Throughput", "Utilização média",
                                             "Ocupação do spool"};
    for (const char* titulo : titulos) cartoes.push_back(new CartaoMetrica(titulo, conteudo));
    gradeDeCartoes = new QGridLayout();
    gradeDeCartoes->setSpacing(12);
    layout->addLayout(gradeDeCartoes);

    // ----- Gráficos ---------------------------------------------------------------------
    graficoConcluidos = new GraficoLinha("Trabalhos concluídos ao longo do tempo", QString(), conteudo);
    graficoThroughput = new GraficoLinha("Throughput (trabalhos por minuto simulado)", QString(), conteudo);
    graficoFila = new GraficoLinha("Tamanho da fila e trabalhos pendentes", QString(), conteudo);
    graficoEstados = new GraficoRosca("Estados dos trabalhos", conteudo);
    graficoUtilizacao = new GraficoBarras("Utilização por impressora", conteudo);
    for (QWidget* grafico : std::initializer_list<QWidget*>{graficoConcluidos, graficoThroughput, graficoFila, graficoEstados}) {
        grafico->setMinimumHeight(230);
    }
    gradeDeGraficos = new QGridLayout();
    gradeDeGraficos->setSpacing(12);
    layout->addLayout(gradeDeGraficos);
    layout->addStretch();

    auto* rolagem = new QScrollArea(this);
    rolagem->setWidgetResizable(true);
    rolagem->setWidget(conteudo);
    rolagem->setFrameShape(QFrame::NoFrame);
    auto* externo = new QVBoxLayout(this);
    externo->setContentsMargins(0, 0, 0, 0);
    externo->addWidget(rolagem);

    reorganizar();
}

QString PaginaDashboard::textoDaSaude() const {
    return textoSaude->text();
}

void PaginaDashboard::resizeEvent(QResizeEvent* evento) {
    Pagina::resizeEvent(evento);
    reorganizar();
}

// Reorganiza as grades conforme a largura (interface responsiva).
void PaginaDashboard::reorganizar() {
    const int largura = width();
    const int colunasCartoes = largura >= 1180 ? 5 : largura >= 760 ? 3 : 2;
    const int colunasGraficos = largura >= 980 ? 2 : 1;
    if (colunasCartoes != colunasDeCartoes) {
        colunasDeCartoes = colunasCartoes;
        for (CartaoMetrica* cartao : cartoes) gradeDeCartoes->removeWidget(cartao);
        for (int c = 0; c < 5; c++) gradeDeCartoes->setColumnStretch(c, 0);
        for (size_t i = 0; i < cartoes.size(); i++) {
            int indice = static_cast<int>(i);
            gradeDeCartoes->addWidget(cartoes[i], indice / colunasCartoes, indice % colunasCartoes);
        }
        for (int c = 0; c < colunasCartoes; c++) gradeDeCartoes->setColumnStretch(c, 1);
    }
    if (colunasGraficos != colunasDeGraficos) {
        colunasDeGraficos = colunasGraficos;
        QWidget* graficos[] = {graficoConcluidos, graficoThroughput, graficoFila, graficoEstados};
        for (QWidget* grafico : graficos) gradeDeGraficos->removeWidget(grafico);
        gradeDeGraficos->removeWidget(graficoUtilizacao);
        for (int i = 0; i < 4; i++) gradeDeGraficos->addWidget(graficos[i], i / colunasGraficos, i % colunasGraficos);
        const int linhaDasBarras = (4 + colunasGraficos - 1) / colunasGraficos;  // logo abaixo dos 4 gráficos
        gradeDeGraficos->addWidget(graficoUtilizacao, linhaDasBarras, 0, 1, colunasGraficos);
        for (int c = 0; c < 2; c++) gradeDeGraficos->setColumnStretch(c, c < colunasGraficos ? 1 : 0);
    }
}

void PaginaDashboard::atualizar(const PacoteDeEstado& pacote, const Historico& historico) {
    const Metricas& m = pacote.metricas;

    // ----- Saúde -------------------------------------------------------------------------
    QColor corSaude = tema::corDaSaude(m.saude);
    pontoDaSaude->setStyleSheet(QString("font-size: 30pt; color: %1;").arg(corSaude.name()));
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
    textoSaude->setStyleSheet(QString("font-size: 18pt; font-weight: 700; color: %1;")
                                  .arg(pacote.simulacaoEncerrada ? tema::CINZA.name() : corSaude.name()));
    detalheDaSaude->setText(
        QString("Workers: %1 online · %2 indisponível(is)     Impressoras: %3 disponível(is) · %4 ocupada(s) · "
                "%5 com falha     Pendentes: %6 (%7 na fila)\n%8")
            .arg(m.workersOnline).arg(m.workersIndisponiveis).arg(m.impressorasLivres).arg(m.impressorasOcupadas)
            .arg(m.impressorasComFalha).arg(m.pendentes).arg(m.tamanhoDaFila).arg(motivo));

    // ----- Cartões (valores reais do núcleo) ----------------------------------------------
    auto inteiro = [](long long valor) { return QString::number(valor); };
    cartoes[RECEBIDOS]->definir(inteiro(m.recebidos), "aceitos pelo spool", tema::AZUL);
    double porcentagemConcluida = m.recebidos > 0 ? static_cast<double>(m.concluidos) / static_cast<double>(m.recebidos) : 0.0;
    cartoes[CONCLUIDOS]->definir(inteiro(m.concluidos), qporcento(porcentagemConcluida) + " dos recebidos", tema::VERDE);
    cartoes[REJEITADOS]->definir(inteiro(m.rejeitados), "spool cheio (backpressure)",
                                 m.rejeitados > 0 ? tema::LARANJA : tema::CINZA);
    cartoes[NA_DLQ]->definir(inteiro(m.naDLQ),
                             pacote.configuracao.limiteDeFalhas > 0
                                 ? QString("limite: %1 falha(s)").arg(pacote.configuracao.limiteDeFalhas)
                                 : QString("sem limite de falhas"),
                             m.naDLQ > 0 ? tema::VERMELHO : tema::CINZA);
    cartoes[PAGINAS]->definir(inteiro(m.paginasImpressas), "confirmadas pelas impressoras", tema::CIANO);
    cartoes[ESPERA]->definir(qsegundos(m.tempos.esperaMedia), "tempo em PRONTO na fila", tema::AMARELO);
    cartoes[RETORNO]->definir(qsegundos(m.tempos.retornoMedio), "da chegada à conclusão", tema::ROXO);
    cartoes[THROUGHPUT]->definir(qdecimal(m.throughputPorMinuto), "trabalhos / min (simulado)", tema::VERDE);
    cartoes[UTILIZACAO]->definir(qporcento(m.utilizacaoMedia), QString("%1 impressora(s) ativa(s)").arg(m.impressorasAtivas),
                                 tema::AZUL);
    double ocupacao = m.capacidade > 0 ? static_cast<double>(m.pendentes) / m.capacidade : 0.0;
    QColor corOcupacao = ocupacao >= 0.9 ? tema::VERMELHO : ocupacao >= 0.7 ? tema::AMARELO : tema::VERDE;
    cartoes[OCUPACAO]->definir(QString("%1 / %2").arg(m.pendentes).arg(m.capacidade),
                               QString("%1 · pico da fila: %2").arg(qporcento(ocupacao)).arg(m.picoDaFila), corOcupacao);

    // ----- Gráficos de linha (amostras do histórico) -----------------------------------------
    SerieDoGrafico concluidos{"concluídos", tema::VERDE, {}, true};
    SerieDoGrafico media{"média do núcleo", tema::AZUL, {}, false};
    SerieDoGrafico recente{"últimos 10 s", tema::LARANJA, {}, false};
    SerieDoGrafico fila{"na fila", tema::AMARELO, {}, true};
    SerieDoGrafico pendentes{"pendentes (fila + imprimindo)", tema::ROXO, {}, false};
    for (const Amostra& a : historico.amostras()) {
        concluidos.pontos.emplace_back(a.tempo, a.concluidos);
        media.pontos.emplace_back(a.tempo, a.throughputMedio);
        recente.pontos.emplace_back(a.tempo, a.taxaRecente);
        fila.pontos.emplace_back(a.tempo, a.fila);
        pendentes.pontos.emplace_back(a.tempo, a.pendentes);
    }
    graficoConcluidos->definirSeries({concluidos});
    graficoThroughput->definirSeries({media, recente});
    graficoFila->definirSeries({fila, pendentes});

    // ----- Estados dos trabalhos (contagens da foto) ---------------------------------------------
    const FotoSpooler& spool = pacote.foto.spooler;
    graficoEstados->definirFatias({
        {"PRONTO", static_cast<double>(spool.fila.size()), tema::corDoTrabalho(EstadoTrabalho::PRONTO)},
        {"IMPRIMINDO", static_cast<double>(m.emExecucao), tema::corDoTrabalho(EstadoTrabalho::IMPRIMINDO)},
        {"CONCLUÍDO", static_cast<double>(spool.concluidos.size()), tema::corDoTrabalho(EstadoTrabalho::CONCLUIDO)},
        {"FALHOU (DLQ)", static_cast<double>(spool.dlq.size()), tema::corDoTrabalho(EstadoTrabalho::FALHOU)},
    });

    // ----- Utilização por impressora -------------------------------------------------------------
    std::vector<BarraDoGrafico> barras;
    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            barras.push_back({qtexto(impressora.nome) + "  (" + qdecimal(impressora.velocidade) + " pág/s)",
                              impressora.utilizacao, tema::corDaImpressora(impressora.estado), qporcento(impressora.utilizacao)});
        }
    }
    graficoUtilizacao->definirBarras(std::move(barras));
}
