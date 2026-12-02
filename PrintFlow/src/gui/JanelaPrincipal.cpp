// =====================================================================================================
// ARQUIVO: JanelaPrincipal.cpp
//
// O QUE É: a montagem da janela e o tratamento dos pacotes, respostas e botões. Tudo aqui roda na
// thread da GUI.
//
// CONCEITOS DE SO:
//   [SO: TROCA DE MENSAGENS] a janela só reage a mensagens: estadoAtualizado (foto nova),
//   atividadeMudou (fila de comandos), comandoConcluido (resposta) e finalizacaoConcluida (pode fechar).
//   Os botões não executam nada no núcleo: eles ENVIAM pedidos pela ponte.
//   [SO: JOIN] ao fechar, a janela não fecha na hora: mostra "Encerrando..." e espera a ponte avisar que
//   todas as threads terminaram (encerramento ordenado, sem travar a tela).
// =====================================================================================================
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

// A posição de cada página no menu (enum simples: P_DASHBOARD = 0, P_IMPRESSORAS = 1, ...).
namespace {
enum IndiceDaPagina { P_DASHBOARD, P_IMPRESSORAS, P_WORKERS, P_SPOOL, P_TRABALHOS, P_DLQ, P_EVENTOS, P_TESTES };
}

JanelaPrincipal::JanelaPrincipal(PonteNucleo& p, QWidget* pai) : QMainWindow(pai), ponte(p) {
    setWindowTitle("PrintFlow · Simulador de Spooling de Impressão");
    resize(1440, 900);
    setMinimumSize(1100, 680);

    // Cria as 8 páginas. Cada uma recebe a ponte (para enviar comandos) e o pai "paginas".
    // [C++] "new" sem "delete" aqui não vaza memória: no Qt, o PAI apaga os filhos quando é apagado.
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

    // Layout: [barra lateral | (barra superior em cima da página atual)].
    // [C++] "auto*" = deixa o compilador deduzir o tipo do ponteiro (≈ "var" do Java/C#).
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

    // A "cortina" que aparece ao fechar, enquanto as threads do núcleo terminam.
    sobreposicao = new QWidget(central);
    sobreposicao->setObjectName("Sobreposicao");
    sobreposicao->setAttribute(Qt::WA_StyledBackground);
    auto* avisoDeEncerramento = new QLabel(
        "Encerrando o PrintFlow...\nAguardando todas as threads do núcleo terminarem com segurança.", sobreposicao);
    avisoDeEncerramento->setAlignment(Qt::AlignCenter);
    auto* layoutSobreposicao = new QVBoxLayout(sobreposicao);
    layoutSobreposicao->addWidget(avisoDeEncerramento);
    sobreposicao->hide();

    // [SO: TROCA DE MENSAGENS] as "caixas de entrada" da janela: o que fazer quando cada mensagem chega.
    // A ponte e a janela estão na mesma thread, então estas chamadas são diretas.
    connect(&ponte, &PonteNucleo::estadoAtualizado, this, &JanelaPrincipal::receberPacote);
    connect(&ponte, &PonteNucleo::atividadeMudou, this, &JanelaPrincipal::mostrarAtividade);
    connect(&ponte, &PonteNucleo::comandoConcluido, this,
            [this](int, QString descricao, bool ok, QString mensagem) { mostrarResultado(descricao, ok, mensagem); });
    connect(&ponte, &PonteNucleo::finalizacaoConcluida, this, [this] { close(); });

    irParaPagina(P_DASHBOARD);
}

// Monta o menu da esquerda: logo, lista de páginas e o indicador de saúde no rodapé.
QWidget* JanelaPrincipal::criarBarraLateral() {
    auto* barra = new QFrame(this);
    barra->setObjectName("BarraLateral");
    barra->setFixedWidth(232);

    auto* logo = new QLabel("PrintFlow", barra);
    logo->setObjectName("Logo");
    auto* subtitulo = new QLabel("Spooling · Sistemas Operacionais", barra);
    subtitulo->setObjectName("TextoFraco");

    navegacao = new QListWidget(barra);
    navegacao->setObjectName("Navegacao");
    navegacao->setFocusPolicy(Qt::NoFocus);
    for (const QString& nome : nomesDasPaginas) navegacao->addItem(nome);
    connect(navegacao, &QListWidget::currentRowChanged, this, [this](int linha) {
        if (linha >= 0) irParaPagina(linha);
    });

    auto* rotuloSaude = new QLabel("Saúde", barra);
    rotuloSaude->setObjectName("TextoFraco");
    saudeNoMenu = new QLabel("—", barra);
    saudeNoMenu->setObjectName("TextoForte");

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

// Monta a barra de cima: título da página, estado da simulação, indicador de comando e os botões.
QWidget* JanelaPrincipal::criarBarraSuperior() {
    auto* barra = new QFrame(this);
    barra->setObjectName("BarraSuperior");

    tituloDaPaginaAtual = new QLabel(barra);
    tituloDaPaginaAtual->setObjectName("TituloDaPagina");
    estadoDaSimulacao = new QLabel(barra);
    estadoDaSimulacao->setObjectName("TextoFraco");
    infoDaSimulacao = new QLabel(barra);
    infoDaSimulacao->setObjectName("TextoFraco");
    infoDaSimulacao->setWordWrap(true);

    indicadorDeComando = new QWidget(barra);
    indicadorDeComando->setStyleSheet("background: transparent;");
    barraOcupada = new QProgressBar(indicadorDeComando);
    barraOcupada->setRange(0, 0);   // faixa 0..0 = barra "animada" sem porcentagem (só indica "ocupado")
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
    linhaTitulo->addWidget(estadoDaSimulacao, 0, Qt::AlignBottom);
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

void JanelaPrincipal::irParaPagina(int indice) {
    if (indice < 0 || indice >= static_cast<int>(listaDePaginas.size())) return;
    paginas->setCurrentIndex(indice);
    {
        // [C++] RAII: enquanto "bloqueio" existir (até o "}"), o menu não emite sinais. Assim, mudar a
        //       linha selecionada aqui não chama irParaPagina de novo (evita um laço infinito).
        const QSignalBlocker bloqueio(navegacao);
        navegacao->setCurrentRow(indice);
    }
    tituloDaPaginaAtual->setText(nomesDasPaginas[static_cast<size_t>(indice)]);
    if (ultimo) listaDePaginas[static_cast<size_t>(indice)]->receber(ultimo, historico);
}

int JanelaPrincipal::quantidadeDePaginas() const {
    return static_cast<int>(listaDePaginas.size());
}

// [SO: TROCA DE MENSAGENS] Receive: chegou uma foto nova do Coletor (via ponte).
// Guarda no histórico, atualiza o topo e o menu e redesenha SÓ a página visível (as outras são
// atualizadas quando o usuário as abrir: irParaPagina entrega o último pacote).
void JanelaPrincipal::receberPacote(PacotePtr pacote) {
    ultimo = pacote;
    historico.registrar(*pacote);
    atualizarBarraSuperior();
    atualizarMenu();

    listaDePaginas[static_cast<size_t>(paginas->currentIndex())]->receber(pacote, historico);
}

void JanelaPrincipal::atualizarBarraSuperior() {
    if (!ultimo) return;
    const bool encerrada = ultimo->simulacaoEncerrada;
    estadoDaSimulacao->setText(QString("Simulação #%1 · %2").arg(ultimo->idSimulacao).arg(encerrada ? "ENCERRADA" : "RODANDO"));
    tema::colorirTexto(estadoDaSimulacao, encerrada ? tema::AMARELO : QColor());
    const Configuracao& c = ultimo->configuracao;
    infoDaSimulacao->setText(QString("t = %1 s simulados  ·  relógio: 1 s simulado = %2 ms  ·  %3  ·  capacidade do spool: %4")
                                 .arg(qdecimal(ultimo->foto.agora), qdecimal(c.msReaisPorSegundoSimulado, 0),
                                      nomeDaPolitica(c.politica))
                                 .arg(c.capacidadeDoSpool));
    botaoDemo->setEnabled(!encerrada);
    botaoEncerrar->setEnabled(!encerrada);
}

// Atualiza os números ao lado de cada item do menu e a cor da saúde geral.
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
    tema::colorirTexto(saudeNoMenu, corSaude);
}

// Mostra "Executando: X (+N na fila)" enquanto houver comandos esperando resposta do Executor.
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
    tema::colorirTexto(mensagemDeStatus, ok ? tema::VERDE : tema::VERMELHO);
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

// Os três botões da barra superior: cada um só ENVIA um pedido pela ponte e volta na hora.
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
    // O comando é uma LAMBDA que recebe o PrintFlow. Ela é criada aqui, mas RODA na thread Executor.
    ponte.enviarComando("Montar demonstração", [](PrintFlow& sistema) {
        return montarDemonstracao(sistema) > 0
                   ? ResultadoComando::sucesso("worker-2, 3 impressoras (4, 2 e 1 pág/s) e 3 processos criados")
                   : ResultadoComando::falha("o sistema não aceitou a demonstração");
    });
}

// Chamado quando o usuário clica no X da janela.
// 1ª vez: RECUSA o fechamento (ignore), cancela os testes da GUI, mostra a cortina e pede à ponte o
//         encerramento ordenado (Executor -> Coletor -> join das threads).
// Quando a ponte avisa "finalizacaoConcluida", o connect do construtor chama close() de novo; agora
// estaFinalizada() é true e a janela fecha de verdade (accept).
void JanelaPrincipal::closeEvent(QCloseEvent* evento) {
    if (ponte.estaFinalizada()) {
        evento->accept();
        return;
    }
    evento->ignore();
    if (fechando) return;
    fechando = true;
    paginaTestes->cancelar();
    sobreposicao->setGeometry(centralWidget()->rect());
    sobreposicao->show();
    sobreposicao->raise();
    ponte.finalizar();
}

void JanelaPrincipal::resizeEvent(QResizeEvent* evento) {
    QMainWindow::resizeEvent(evento);
    if (sobreposicao->isVisible()) sobreposicao->setGeometry(centralWidget()->rect());
}
