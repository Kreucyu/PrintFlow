#include "gui/paginas/PaginaTestes.hpp"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/Tabela.hpp"
#include "testes/Cenarios.hpp"

namespace {
Celula celulaDoResultado(ResultadoDoCenario resultado) {
    switch (resultado) {
        case ResultadoDoCenario::RODANDO: return celulaTexto("⏳ rodando", tema::AZUL, true);
        case ResultadoDoCenario::PASSOU:  return celulaTexto("✔ passou", tema::VERDE, true);
        case ResultadoDoCenario::FALHOU:  return celulaTexto("✘ falhou", tema::VERMELHO, true);
        case ResultadoDoCenario::NAO_EXECUTADO: break;
    }
    return celulaTexto("—", tema::TEXTO_FRACO, true);
}
}

PaginaTestes::PaginaTestes(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    processo = new QProcess(this);
    processo->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    processo->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* argumentos) {
        const unsigned long CRIAR_SEM_JANELA = 0x08000000;
        argumentos->flags |= CRIAR_SEM_JANELA;
    });
#endif
    connect(processo, &QProcess::readyRead, this, &PaginaTestes::lerSaida);
    connect(processo, &QProcess::finished, this, &PaginaTestes::aoTerminar);

    botaoExecutar = criarBotao("▶  Executar selecionado", "primario", this);
    botaoTodos = criarBotao("Executar todos", "", this);
    botaoCancelar = criarBotao("Cancelar", "perigo", this);
    situacao = new QLabel(this);
    situacao->setObjectName("TextoFraco");
    auto* barra = criarBarra({botaoExecutar, botaoTodos, botaoCancelar});
    barra->addSpacing(12);
    barra->addWidget(situacao, 1);

    lista = new Tabela({"Nº", "Cenário", "Conceitos", "Resultado"}, this);
    lista->permitirOrdenacao(false);
    lista->definirColunas({44, 260, 300, 110}, 2);
    saida = new QPlainTextEdit(this);
    saida->setReadOnly(true);
    saida->setPlaceholderText("A saída do teste aparece aqui, ao vivo.");
    saida->setMaximumBlockCount(20000);

    auto* divisor = criarDivisor(Qt::Horizontal, lista, saida);
    divisor->setStretchFactor(1, 2);
    divisor->setSizes({720, 480});

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Os cenários são os mesmos da CLI. Eles rodam em um processo separado (printflow.exe), cada um com o "
        "próprio PrintFlow: não interferem na simulação desta janela.", this));
    layout->addWidget(divisor, 1);

    aoClicar(botaoExecutar, lista, [this](int numero) { executar(numero); });
    connect(botaoTodos, &QPushButton::clicked, this, &PaginaTestes::executarTodos);
    connect(botaoCancelar, &QPushButton::clicked, this, &PaginaTestes::cancelar);
    connect(lista, &Tabela::selecaoMudou, this, [this] { atualizarBotoes(); });
    connect(lista, &Tabela::linhaAtivada, this, [this](const QString& chave) { executar(chave.toInt()); });

    atualizarLista();
    atualizarBotoes();
}

QString PaginaTestes::caminhoDoExecutavel() const {
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + "/printflow.exe";
#else
    return QCoreApplication::applicationDirPath() + "/printflow";
#endif
}

bool PaginaTestes::executando() const {
    return processo->state() != QProcess::NotRunning;
}

ResultadoDoCenario PaginaTestes::resultado(int numero) const {
    const auto item = resultados.find(numero);
    return item == resultados.end() ? ResultadoDoCenario::NAO_EXECUTADO : item->second;
}

bool PaginaTestes::executar(int numero) {
    return iniciarProcesso({"--sem-cores", "--cenario", QString::number(numero)},
                           QString("Executando o cenário %1...").arg(numero));
}

bool PaginaTestes::executarTodos() {
    if (!executando()) resultados.clear();
    return iniciarProcesso({"--sem-cores", "--testes"}, "Executando todos os cenários...");
}

bool PaginaTestes::iniciarProcesso(const QStringList& argumentos, const QString& descricao) {
    if (executando()) return false;
    const QString programa = caminhoDoExecutavel();
    if (!QFileInfo::exists(programa)) {
        situacao->setText("printflow.exe não encontrado ao lado da GUI (" + programa + ").");
        return false;
    }
    saida->clear();
    restoDaSaida.clear();
    cenarioAtual = 0;
    processo->start(programa, argumentos);
    situacao->setText(descricao);
    atualizarLista();
    atualizarBotoes();
    return true;
}

void PaginaTestes::cancelar() {
    if (!executando()) return;
    processo->kill();
    saida->appendPlainText("\n[cancelado pelo usuário]");
}

void PaginaTestes::lerSaida() {
    restoDaSaida += processo->readAll();
    for (qsizetype fim = restoDaSaida.indexOf('\n'); fim >= 0; fim = restoDaSaida.indexOf('\n')) {
        const QString linha = QString::fromUtf8(restoDaSaida.left(fim)).remove('\r');
        restoDaSaida.remove(0, fim + 1);
        processarLinha(linha);
    }
}

void PaginaTestes::processarLinha(const QString& linha) {
    saida->appendPlainText(linha);

    static const QRegularExpression inicio("^\\s*CENÁRIO\\s+(\\d+)\\s");
    const QRegularExpressionMatch achado = inicio.match(linha);
    if (achado.hasMatch()) {
        cenarioAtual = achado.captured(1).toInt();
        resultados[cenarioAtual] = ResultadoDoCenario::RODANDO;
        situacao->setText(QString("Executando o cenário %1...").arg(cenarioAtual));
        atualizarLista();
    } else if (cenarioAtual > 0 && linha.contains("RESULTADO: ")) {
        resultados[cenarioAtual] = linha.contains("PASSOU") ? ResultadoDoCenario::PASSOU : ResultadoDoCenario::FALHOU;
        atualizarLista();
    }
}

void PaginaTestes::aoTerminar(int codigo, QProcess::ExitStatus status) {
    lerSaida();
    if (!restoDaSaida.isEmpty()) processarLinha(QString::fromUtf8(restoDaSaida));
    restoDaSaida.clear();
    for (auto& [numero, valor] : resultados) {
        if (valor == ResultadoDoCenario::RODANDO) valor = ResultadoDoCenario::FALHOU;
    }
    if (status == QProcess::CrashExit) situacao->setText("O processo de teste foi interrompido.");
    else situacao->setText(codigo == 0 ? "Concluído: tudo passou." : QString("Concluído com %1 falha(s).").arg(codigo));
    atualizarLista();
    atualizarBotoes();
}

void PaginaTestes::atualizarLista() {
    std::vector<LinhaDaTabela> linhas;
    for (const cenarios::Cenario& cenario : cenarios::catalogo()) {
        linhas.push_back({QString::number(cenario.numero),
                          {celulaInteiro(cenario.numero),
                           celulaTexto(qtexto(cenario.titulo), QColor(), true),
                           celulaTexto(qtexto(cenario.conceitos), tema::TEXTO_FRACO),
                           celulaDoResultado(resultado(cenario.numero))}});
    }
    lista->atualizar(std::move(linhas));
}

void PaginaTestes::atualizarBotoes() {
    const bool rodando = executando();
    botaoExecutar->setEnabled(!rodando && !lista->chaveSelecionada().isEmpty());
    botaoTodos->setEnabled(!rodando);
    botaoCancelar->setEnabled(rodando);
}
