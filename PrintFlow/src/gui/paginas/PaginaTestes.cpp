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

PaginaTestes::PaginaTestes(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    informacoes = cenarios::informacoes();
    processo = new QProcess(this);
    processo->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    // Não abrir uma janela de console para o processo de teste.
    processo->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* argumentos) {
        const unsigned long CRIAR_SEM_JANELA = 0x08000000;  // CREATE_NO_WINDOW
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
    auto* barra = new QHBoxLayout();
    barra->setSpacing(8);
    barra->addWidget(botaoExecutar);
    barra->addWidget(botaoTodos);
    barra->addWidget(botaoCancelar);
    barra->addSpacing(12);
    barra->addWidget(situacao, 1);

    lista = new Tabela({"Nº", "Cenário", "Conceitos", "Resultado"}, this);
    lista->permitirOrdenacao(false);
    lista->definirLarguraDaColuna(0, 44);
    lista->definirLarguraDaColuna(1, 260);
    lista->definirLarguraDaColuna(2, 300);
    lista->definirLarguraDaColuna(3, 110);
    lista->definirColunaElastica(2);  // "Conceitos"
    saida = new QPlainTextEdit(this);
    saida->setReadOnly(true);
    saida->setPlaceholderText("A saída do teste aparece aqui, ao vivo.");
    saida->setMaximumBlockCount(20000);

    auto* divisor = new QSplitter(Qt::Horizontal, this);
    divisor->addWidget(lista);
    divisor->addWidget(saida);
    divisor->setStretchFactor(0, 3);
    divisor->setStretchFactor(1, 2);
    divisor->setSizes({720, 480});
    divisor->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco(
        "Os cenários são os mesmos da CLI. Eles rodam em um processo separado (printflow.exe), cada um com o "
        "próprio PrintFlow: não interferem na simulação desta janela.", this));
    layout->addWidget(divisor, 1);

    connect(botaoExecutar, &QPushButton::clicked, this, [this] {
        int numero = lista->chaveSelecionada().toInt();
        if (numero > 0) executar(numero);
    });
    connect(botaoTodos, &QPushButton::clicked, this, [this] { executar(0); });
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

int PaginaTestes::resultado(int numero) const {
    auto item = resultados.find(numero);
    return item == resultados.end() ? -1 : item->second;
}

bool PaginaTestes::executar(int numero) {
    if (executando()) return false;
    const QString programa = caminhoDoExecutavel();
    if (!QFileInfo::exists(programa)) {
        situacao->setText("printflow.exe não encontrado ao lado da GUI (" + programa + ").");
        return false;
    }
    saida->clear();
    restoDaSaida.clear();
    cenarioAtual = numero;
    if (numero == 0) {
        for (const auto& info : informacoes) resultados.erase(info.numero);
    } else {
        resultados[numero] = 2;
    }
    QStringList argumentos;
    if (numero == 0) argumentos << "--testes";
    else argumentos << "--cenario" << QString::number(numero);
    argumentos << "--sem-cores";
    processo->start(programa, argumentos);
    situacao->setText(numero == 0 ? "Executando todos os cenários..." : QString("Executando o cenário %1...").arg(numero));
    atualizarLista();
    atualizarBotoes();
    return true;
}

void PaginaTestes::cancelar() {
    if (!executando()) return;
    processo->kill();  // mata só o processo de teste (isolado da GUI)
    saida->appendPlainText("\n[cancelado pelo usuário]");
}

void PaginaTestes::lerSaida() {
    restoDaSaida += processo->readAll();
    int fim;
    while ((fim = restoDaSaida.indexOf('\n')) >= 0) {
        QString linha = QString::fromUtf8(restoDaSaida.left(fim)).remove('\r');
        restoDaSaida.remove(0, fim + 1);
        processarLinha(linha);
    }
}

void PaginaTestes::processarLinha(const QString& linhaBruta) {
    static const QRegularExpression cores("\x1b\\[[0-9;]*m");  // por garantia (rodamos com --sem-cores)
    QString linha = linhaBruta;
    linha.remove(cores);
    saida->appendPlainText(linha);

    static const QRegularExpression inicio("^\\s*CENÁRIO\\s+(\\d+)\\s");
    QRegularExpressionMatch achado = inicio.match(linha);
    if (achado.hasMatch()) {
        cenarioAtual = achado.captured(1).toInt();
        resultados[cenarioAtual] = 2;
        situacao->setText(QString("Executando o cenário %1...").arg(cenarioAtual));
        atualizarLista();
    } else if (linha.contains("RESULTADO: PASSOU") && cenarioAtual > 0) {
        resultados[cenarioAtual] = 1;
        atualizarLista();
    } else if (linha.contains("RESULTADO: FALHOU") && cenarioAtual > 0) {
        resultados[cenarioAtual] = 0;
        atualizarLista();
    }
}

void PaginaTestes::aoTerminar(int codigo, QProcess::ExitStatus status) {
    lerSaida();
    if (!restoDaSaida.isEmpty()) processarLinha(QString::fromUtf8(restoDaSaida));
    restoDaSaida.clear();
    for (auto& [numero, valor] : resultados) {
        if (valor == 2) valor = 0;  // ficou "rodando" = não terminou (cancelado ou travou)
    }
    if (status == QProcess::CrashExit) situacao->setText("O processo de teste foi interrompido.");
    else situacao->setText(codigo == 0 ? "Concluído: tudo passou." : QString("Concluído com %1 falha(s).").arg(codigo));
    atualizarLista();
    atualizarBotoes();
}

void PaginaTestes::atualizarLista() {
    std::vector<LinhaDaTabela> linhas;
    for (const auto& info : informacoes) {
        int r = resultado(info.numero);
        QString texto = r == 1 ? "✔ passou" : r == 0 ? "✘ falhou" : r == 2 ? "⏳ rodando" : "—";
        QColor cor = r == 1 ? tema::VERDE : r == 0 ? tema::VERMELHO : r == 2 ? tema::AZUL : tema::TEXTO_FRACO;
        linhas.push_back({QString::number(info.numero),
                          {celulaNumero(info.numero, QString::number(info.numero)),
                           celulaTexto(qtexto(info.titulo), QColor(), true),
                           celulaTexto(qtexto(info.conceitos), tema::TEXTO_FRACO),
                           celulaTexto(texto, cor, true)}});
    }
    lista->atualizar(std::move(linhas));
}

void PaginaTestes::atualizarBotoes() {
    const bool rodando = executando();
    botaoExecutar->setEnabled(!rodando && !lista->chaveSelecionada().isEmpty());
    botaoTodos->setEnabled(!rodando);
    botaoCancelar->setEnabled(rodando);
}
