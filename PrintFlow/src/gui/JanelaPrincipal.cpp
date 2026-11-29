#include "gui/JanelaPrincipal.hpp"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/dialogos/Dialogos.hpp"
#include "gui/paginas/PaginaDLQ.hpp"
#include "gui/paginas/PaginaDashboard.hpp"
#include "gui/paginas/PaginaEventos.hpp"
#include "gui/paginas/PaginaImpressoras.hpp"
#include "gui/paginas/PaginaSpool.hpp"
#include "gui/paginas/PaginaTestes.hpp"
#include "gui/paginas/PaginaTrabalhos.hpp"
#include "gui/paginas/PaginaWorkers.hpp"
#include "interface/Demonstracao.hpp"

namespace {
enum IndiceDaPagina { P_DASHBOARD, P_IMPRESSORAS, P_WORKERS, P_SPOOL, P_TRABALHOS, P_DLQ, P_EVENTOS, P_TESTES };
}

JanelaPrincipal::JanelaPrincipal(PonteNucleo& p, QWidget* pai) : QMainWindow(pai), ponte(p) {
    setWindowTitle("PrintFlow · Simulador de Spooling de Impressão");
    resize(1440, 900);
    setMinimumSize(1100, 680);

    // ----- Páginas -----------------------------------------------------------------
    paginas = new QStackedWidget(this);
    paginaDashboard = new PaginaDashboard(ponte, paginas);
    paginaImpressoras = new PaginaImpressoras(ponte, paginas);
    paginaWorkers = new PaginaWorkers(ponte, paginas);
    paginaSpool = new PaginaSpool(ponte, paginas);
    paginaTrabalhos = new PaginaTrabalhos(ponte, paginas);
    paginaDLQ = new PaginaDLQ(ponte, paginas);
    paginaEventos = new PaginaEventos(ponte, paginas);
    paginaTestes = new PaginaTestes(ponte, paginas);
    listaDePaginas = {paginaDashboard, paginaImpressoras, paginaWorkers, paginaSpool,
                      paginaTrabalhos, paginaDLQ, paginaEventos, paginaTestes};
    nomesDasPaginas = {"Dashboard", "Impressoras", "Workers", "Spool (fila)", "Trabalhos", "DLQ", "Eventos", "Testes"};
    for (Pagina* pagina : listaDePaginas) paginas->addWidget(pagina);

    // ----- Montagem: barra lateral | (barra superior + páginas) ----------------------
    auto* direita = new QWidget(this);
    auto* layoutDireita = new QVBoxLayout(direita);
    layoutDireita->setContentsMargins(0, 0, 0, 0);
    layoutDireita->setSpacing(0);
    layoutDireita->addWidget(criarBarraSuperior());
    layoutDireita->addWidget(paginas, 1);

    auto* central = new QWidget(this);
    auto* layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(criarBarraLateral());
    layout->addWidget(direita, 1);
    setCentralWidget(central);

    mensagemDeStatus = new QLabel("Pronto.", this);
    statusBar()->addWidget(mensagemDeStatus, 1);

    // Camada escura mostrada enquanto a aplicação encerra as threads.
    sobreposicao = new QWidget(central);
    sobreposicao->setObjectName("Sobreposicao");
    sobreposicao->setAttribute(Qt::WA_StyledBackground);
    auto* avisoDeEncerramento = new QLabel(
        "Encerrando o PrintFlow...\nAguardando todas as threads do núcleo terminarem com segurança.", sobreposicao);
    avisoDeEncerramento->setAlignment(Qt::AlignCenter);
    auto* layoutSobreposicao = new QVBoxLayout(sobreposicao);
    layoutSobreposicao->addWidget(avisoDeEncerramento);
    sobreposicao->hide();

    // ----- Ligações com a ponte (tudo chega na thread da GUI) ------------------------
    connect(&ponte, &PonteNucleo::estadoAtualizado, this, &JanelaPrincipal::receberPacote);
    connect(&ponte, &PonteNucleo::atividadeMudou, this, &JanelaPrincipal::mostrarAtividade);
    connect(&ponte, &PonteNucleo::comandoConcluido, this,
            [this](int, QString descricao, bool ok, QString mensagem) { mostrarResultado(descricao, ok, mensagem); });
    connect(&ponte, &PonteNucleo::finalizacaoConcluida, this, [this] { close(); });

    irParaPagina(P_DASHBOARD);
}

// =============================================================================
// Montagem
// =============================================================================
QWidget* JanelaPrincipal::criarBarraLateral() {
    auto* barra = new QFrame(this);
    barra->setObjectName("BarraLateral");
    barra->setFixedWidth(220);

    auto* logo = new QLabel("PrintFlow", barra);
    logo->setObjectName("Logo");
    auto* subtitulo = new QLabel("Spooling · Sistemas Operacionais", barra);
    subtitulo->setObjectName("SubtituloLogo");

    navegacao = new QListWidget(barra);
    navegacao->setObjectName("Navegacao");
    navegacao->setFocusPolicy(Qt::NoFocus);
    for (const QString& nome : nomesDasPaginas) navegacao->addItem(nome);
    connect(navegacao, &QListWidget::currentRowChanged, this, [this](int linha) {
        if (linha >= 0) irParaPagina(linha);
    });

    auto* rotuloSaude = new QLabel("SAÚDE", barra);
    rotuloSaude->setObjectName("TituloDoCartao");
    saudeNoMenu = new QLabel("—", barra);
    saudeNoMenu->setStyleSheet("font-weight: 700; background: transparent;");

    auto* layout = new QVBoxLayout(barra);
    layout->setContentsMargins(0, 18, 0, 16);
    layout->setSpacing(4);
    auto* cabecalho = new QVBoxLayout();
    cabecalho->setContentsMargins(20, 0, 16, 14);
    cabecalho->addWidget(logo);
    cabecalho->addWidget(subtitulo);
    layout->addLayout(cabecalho);
    layout->addWidget(navegacao, 1);
    auto* rodape = new QVBoxLayout();
    rodape->setContentsMargins(20, 8, 16, 0);
    rodape->addWidget(rotuloSaude);
    rodape->addWidget(saudeNoMenu);
    layout->addLayout(rodape);
    return barra;
}

QWidget* JanelaPrincipal::criarBarraSuperior() {
    auto* barra = new QFrame(this);
    barra->setObjectName("BarraSuperior");

    tituloDaPaginaAtual = new QLabel(barra);
    tituloDaPaginaAtual->setObjectName("TituloDaPagina");
    pilulaDaSimulacao = new QLabel(barra);
    infoDaSimulacao = new QLabel(barra);
    infoDaSimulacao->setObjectName("InfoDaSimulacao");

    // Indicador "comando em execução": barra animada + descrição.
    indicadorDeComando = new QWidget(barra);
    indicadorDeComando->setStyleSheet("background: transparent;");
    barraOcupada = new QProgressBar(indicadorDeComando);
    barraOcupada->setRange(0, 0);  // 0..0 = animação "ocupado" (sem porcentagem)
    barraOcupada->setTextVisible(false);
    barraOcupada->setFixedWidth(90);
    textoDoComando = new QLabel(indicadorDeComando);
    textoDoComando->setObjectName("IndicadorDeComando");
    auto* layoutIndicador = new QHBoxLayout(indicadorDeComando);
    layoutIndicador->setContentsMargins(0, 0, 0, 0);
    layoutIndicador->setSpacing(8);
    layoutIndicador->addWidget(barraOcupada);
    layoutIndicador->addWidget(textoDoComando);
    indicadorDeComando->hide();

    botaoDemo = new QPushButton("Demo", barra);
    botaoDemo->setToolTip("Cria worker-2, 3 impressoras (4, 2 e 1 pág/s) e 3 processos, igual ao comando 'demo' da CLI");
    botaoNovaSimulacao = new QPushButton("Nova simulação...", barra);
    botaoNovaSimulacao->setProperty("tipo", "primario");
    botaoEncerrar = new QPushButton("Encerrar simulação", barra);
    botaoEncerrar->setProperty("tipo", "perigo");
    for (QPushButton* botao : {botaoDemo, botaoNovaSimulacao, botaoEncerrar}) botao->setCursor(Qt::PointingHandCursor);
    connect(botaoDemo, &QPushButton::clicked, this, &JanelaPrincipal::pedirDemonstracao);
    connect(botaoNovaSimulacao, &QPushButton::clicked, this, &JanelaPrincipal::pedirNovaSimulacao);
    connect(botaoEncerrar, &QPushButton::clicked, this, &JanelaPrincipal::pedirEncerramento);

    auto* textos = new QVBoxLayout();
    textos->setSpacing(2);
    auto* linhaTitulo = new QHBoxLayout();
    linhaTitulo->setSpacing(12);
    linhaTitulo->addWidget(tituloDaPaginaAtual);
    linhaTitulo->addWidget(pilulaDaSimulacao);
    linhaTitulo->addStretch();
    textos->addLayout(linhaTitulo);
    textos->addWidget(infoDaSimulacao);

    auto* layout = new QHBoxLayout(barra);
    layout->setContentsMargins(20, 12, 20, 12);
    layout->setSpacing(10);
    layout->addLayout(textos, 1);
    layout->addWidget(indicadorDeComando);
    layout->addSpacing(8);
    layout->addWidget(botaoDemo);
    layout->addWidget(botaoNovaSimulacao);
    layout->addWidget(botaoEncerrar);
    return barra;
}

// =============================================================================
// Navegação e atualização
// =============================================================================
void JanelaPrincipal::irParaPagina(int indice) {
    if (indice < 0 || indice >= static_cast<int>(listaDePaginas.size())) return;
    paginas->setCurrentIndex(indice);
    {
        const QSignalBlocker bloqueio(navegacao);
        navegacao->setCurrentRow(indice);
    }
    tituloDaPaginaAtual->setText(nomesDasPaginas[static_cast<size_t>(indice)]);
    if (ultimo) listaDePaginas[static_cast<size_t>(indice)]->receber(ultimo, historico);  // mostra já o mais recente
}

int JanelaPrincipal::quantidadeDePaginas() const {
    return static_cast<int>(listaDePaginas.size());
}

QString JanelaPrincipal::tituloDaPagina(int indice) const {
    return nomesDasPaginas[static_cast<size_t>(indice)];
}

void JanelaPrincipal::receberPacote(PacotePtr pacote) {
    ultimo = pacote;
    historico.registrar(*pacote);  // o histórico é atualizado mesmo com outra página na tela
    atualizarBarraSuperior();
    atualizarMenu();
    // Só a página visível redesenha (as outras atualizam quando forem abertas).
    listaDePaginas[static_cast<size_t>(paginas->currentIndex())]->receber(pacote, historico);
}

void JanelaPrincipal::atualizarBarraSuperior() {
    if (!ultimo) return;
    const bool encerrada = ultimo->simulacaoEncerrada;
    const QColor cor = encerrada ? tema::CINZA : tema::VERDE;
    pilulaDaSimulacao->setText(QString("●  SIMULAÇÃO #%1 · %2").arg(ultimo->idSimulacao).arg(encerrada ? "ENCERRADA" : "RODANDO"));
    pilulaDaSimulacao->setStyleSheet(
        QString("color: %1; border: 1px solid %1; border-radius: 10px; padding: 2px 10px; font-weight: 600; "
                "font-size: 9pt; background: transparent;").arg(cor.name()));
    const Configuracao& c = ultimo->configuracao;
    infoDaSimulacao->setText(QString("t = %1 s simulados   ·   relógio: 1 s simulado = %2 ms   ·   %3   ·   capacidade do spool: %4")
                                 .arg(qdecimal(ultimo->foto.agora), qdecimal(c.msReaisPorSegundoSimulado, 0),
                                      nomeDaPolitica(c.politica))
                                 .arg(c.capacidadeDoSpool));
    botaoDemo->setEnabled(!encerrada);
    botaoEncerrar->setEnabled(!encerrada);
}

void JanelaPrincipal::atualizarMenu() {
    if (!ultimo) return;
    const Metricas& m = ultimo->metricas;
    const FotoSpooler& spool = ultimo->foto.spooler;
    size_t totalDeTrabalhos = spool.fila.size() + static_cast<size_t>(m.emExecucao) + spool.concluidos.size() + spool.dlq.size();
    const QString contagens[] = {QString(), QString::number(m.impressorasAtivas), QString::number(m.workersTotal),
                                 QString::number(spool.fila.size()), QString::number(totalDeTrabalhos),
                                 QString::number(spool.dlq.size()), QString(), QString()};
    for (int i = 0; i < navegacao->count(); i++) {
        QString texto = nomesDasPaginas[static_cast<size_t>(i)];
        if (!contagens[i].isEmpty()) texto += "   " + contagens[i];
        if (navegacao->item(i)->text() != texto) navegacao->item(i)->setText(texto);
    }
    if (spool.dlq.empty()) navegacao->item(P_DLQ)->setData(Qt::ForegroundRole, QVariant());
    else navegacao->item(P_DLQ)->setForeground(QBrush(tema::VERMELHO));

    const QColor corSaude = ultimo->simulacaoEncerrada ? tema::CINZA : tema::corDaSaude(m.saude);
    saudeNoMenu->setText("●  " + QString(ultimo->simulacaoEncerrada ? "ENCERRADA" : nomeDaSaude(m.saude)));
    saudeNoMenu->setStyleSheet(QString("font-weight: 700; background: transparent; color: %1;").arg(corSaude.name()));
}

// =============================================================================
// Comandos: indicador de execução e resultado
// =============================================================================
void JanelaPrincipal::mostrarAtividade(int pendentes, const QString& emExecucao) {
    if (pendentes <= 0) {
        indicadorDeComando->hide();
        return;
    }
    QString texto = emExecucao.isEmpty() ? QString("Aguardando o Executor...") : "Executando: " + emExecucao;
    if (pendentes > 1) texto += QString("   (+%1 na fila)").arg(pendentes - 1);
    textoDoComando->setText(texto);
    indicadorDeComando->show();
}

void JanelaPrincipal::mostrarResultado(const QString& descricao, bool ok, const QString& mensagem) {
    QString texto = (ok ? "✔  " : "✘  ") + descricao;
    if (!mensagem.isEmpty()) texto += "  —  " + mensagem;
    mensagemDeStatus->setText(texto);
    mensagemDeStatus->setStyleSheet(QString("background: transparent; color: %1;").arg((ok ? tema::VERDE : tema::VERMELHO).name()));
}

bool JanelaPrincipal::indicadorDeComandoVisivel() const {
    return indicadorDeComando->isVisibleTo(this);
}

QString JanelaPrincipal::textoDoIndicadorDeComando() const {
    return textoDoComando->text();
}

QString JanelaPrincipal::ultimaMensagemDeStatus() const {
    return mensagemDeStatus->text();
}

void JanelaPrincipal::pedirNovaSimulacao() {
    Configuracao configuracao = ultimo ? ultimo->configuracao : Configuracao{};
    bool demonstracao = false;
    if (dialogos::novaSimulacao(this, configuracao, demonstracao)) ponte.novaSimulacao(configuracao, demonstracao);
}

void JanelaPrincipal::pedirEncerramento() {
    if (dialogos::confirmar(this, "Encerrar simulação",
                            "Encerrar a simulação atual? As threads são acordadas e finalizadas na ordem segura; "
                            "trabalhos não concluídos ficam preservados na fila (visíveis até criar outra simulação).",
                            "Encerrar")) {
        ponte.encerrarSimulacao();
    }
}

void JanelaPrincipal::pedirDemonstracao() {
    ponte.enviarComando("Montar demonstração", [](PrintFlow& sistema) {
        return montarDemonstracao(sistema) > 0
                   ? ResultadoComando::sucesso("worker-2, 3 impressoras (4, 2 e 1 pág/s) e 3 processos criados")
                   : ResultadoComando::falha("o sistema não aceitou a demonstração");
    });
}

// =============================================================================
// Fechamento seguro
// =============================================================================
void JanelaPrincipal::closeEvent(QCloseEvent* evento) {
    if (ponte.estaFinalizada()) {  // tudo já terminou: pode fechar
        evento->accept();
        return;
    }
    evento->ignore();  // ainda não: primeiro encerramos o núcleo sem travar a tela
    if (fechando) return;
    fechando = true;
    paginaTestes->cancelar();  // mata o processo de teste, se houver
    sobreposicao->setGeometry(centralWidget()->rect());
    sobreposicao->show();
    sobreposicao->raise();
    ponte.finalizar();  // quando terminar, a ponte avisa e chamamos close() de novo
}

void JanelaPrincipal::resizeEvent(QResizeEvent* evento) {
    QMainWindow::resizeEvent(evento);
    if (sobreposicao->isVisible()) sobreposicao->setGeometry(centralWidget()->rect());
}
