// =====================================================================================================
// ARQUIVO: Dialogos.cpp
//
// O QUE É: a implementação dos diálogos (ver Dialogos.hpp). Todos seguem o mesmo roteiro:
//   1) monta o "Esqueleto" (título, explicação, formulário, área de erro, botões OK/Cancelar);
//   2) adiciona os campos;
//   3) ao clicar OK, VALIDA (com as funções de nucleo/Validacao.hpp); se houver erro, mostra em vermelho
//      e o diálogo continua aberto;
//   4) dialogo.exec() mostra o diálogo e ESPERA o usuário (diálogo modal). Enquanto isso o Qt roda um
//      laço de eventos local, então a janela continua recebendo os pacotes do Coletor normalmente.
// =====================================================================================================
#include "gui/dialogos/Dialogos.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "interface/LeituraDeNumeros.hpp"
#include "nucleo/Validacao.hpp"

namespace dialogos {
namespace {
// A parte comum de todos os diálogos. [C++] "QDialog dialogo" é um campo-VALOR (não ponteiro): o
// diálogo vive dentro do Esqueleto e morre junto com ele, no fim da função que o criou (RAII).
struct Esqueleto {
    QDialog dialogo;
    QFormLayout* formulario;
    QLabel* erro;
    QDialogButtonBox* botoes;

    Esqueleto(QWidget* pai, const QString& titulo, const QString& explicacao) : dialogo(pai) {
        dialogo.setWindowTitle(titulo);
        dialogo.setMinimumWidth(420);
        auto* layout = new QVBoxLayout(&dialogo);
        layout->setContentsMargins(20, 18, 20, 16);
        layout->setSpacing(12);
        auto* rotuloTitulo = new QLabel(titulo, &dialogo);
        rotuloTitulo->setObjectName("TituloDeSecao");
        layout->addWidget(rotuloTitulo);
        if (!explicacao.isEmpty()) {
            auto* rotulo = new QLabel(explicacao, &dialogo);
            rotulo->setObjectName("TextoFraco");
            rotulo->setWordWrap(true);
            layout->addWidget(rotulo);
        }
        formulario = new QFormLayout();
        formulario->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        formulario->setHorizontalSpacing(12);
        formulario->setVerticalSpacing(8);
        layout->addLayout(formulario);
        erro = new QLabel(&dialogo);
        tema::colorirTexto(erro, tema::VERMELHO);
        erro->setWordWrap(true);
        erro->hide();
        layout->addWidget(erro);
        botoes = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialogo);
        botoes->button(QDialogButtonBox::Ok)->setProperty("tipo", "primario");
        botoes->button(QDialogButtonBox::Cancel)->setText("Cancelar");
        layout->addWidget(botoes);
        QObject::connect(botoes, &QDialogButtonBox::rejected, &dialogo, &QDialog::reject);
    }
    void mostrarErro(const QString& texto) {
        erro->setText(texto);
        erro->show();
    }
};

QDoubleSpinBox* campoDecimal(double minimo, double maximo, double valor, int casas, const QString& sufixo) {
    auto* campo = new QDoubleSpinBox();
    campo->setRange(minimo, maximo);
    campo->setDecimals(casas);
    campo->setValue(valor);
    campo->setSuffix(sufixo);
    return campo;
}

QSpinBox* campoInteiro(int minimo, int maximo, int valor) {
    auto* campo = new QSpinBox();
    campo->setRange(minimo, maximo);
    campo->setValue(valor);
    return campo;
}
}

bool novaImpressora(QWidget* pai, const PacoteDeEstado& pacote, DadosDaImpressora& dados) {
    Esqueleto e(pai, "Adicionar impressora",
                "A impressora entra DISPONIVEL e já pode receber o próximo trabalho da fila.");
    auto* nome = new QLineEdit(dados.nome);
    nome->setPlaceholderText("ex.: Laser-D");
    auto* velocidade = campoDecimal(0.1, 100.0, dados.velocidade, 1, " pág/s");
    auto* worker = new QComboBox();
    for (const FotoWorker& w : pacote.foto.workers) {
        worker->addItem(QString("#%1 %2 (%3)").arg(w.id).arg(qtexto(w.nome)).arg(nomeDoEstado(w.estado)), w.id);
    }
    e.formulario->addRow("Nome", nome);
    e.formulario->addRow("Velocidade", velocidade);
    e.formulario->addRow("Worker", worker);
    // Validação ao clicar OK. Só chama accept() (fecha com "OK") se estiver tudo certo.
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, [&] {
        if (nome->text().trimmed().isEmpty()) return e.mostrarErro("Informe um nome.");
        const std::string invalido = validarTexto("nome da impressora", nome->text().trimmed().toStdString());
        if (!invalido.empty()) return e.mostrarErro(qtexto(invalido));
        if (worker->count() == 0) return e.mostrarErro("Não há workers. Adicione um worker primeiro.");
        e.dialogo.accept();
    });
    if (e.dialogo.exec() != QDialog::Accepted) return false;
    dados.nome = nome->text().trimmed();
    dados.velocidade = velocidade->value();
    dados.idWorker = worker->currentData().toInt();
    return true;
}

bool novoWorker(QWidget* pai, QString& nome) {
    Esqueleto e(pai, "Adicionar worker", "O worker começa ONLINE e sem impressoras.");
    auto* campo = new QLineEdit();
    campo->setPlaceholderText("vazio = nome automático (worker-N)");
    e.formulario->addRow("Nome", campo);
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, [&] {
        const std::string invalido = validarTexto("nome do worker", campo->text().trimmed().toStdString());
        if (!invalido.empty()) return e.mostrarErro(qtexto(invalido));
        e.dialogo.accept();
    });
    if (e.dialogo.exec() != QDialog::Accepted) return false;
    nome = campo->text().trimmed();
    return true;
}

// Cada linha: "arquivo páginas [intervalo]", ex.: "relatorio.pdf 10 2,5" (aceita vírgula ou ponto).
// Para no primeiro erro e devolve a mensagem; "" = tudo certo.
QString lerPedidos(const QString& texto, std::vector<PedidoDeImpressao>& pedidos) {
    pedidos.clear();
    const QStringList linhas = texto.split('\n', Qt::SkipEmptyParts);
    for (const QString& linha : linhas) {
        const QStringList partes = linha.simplified().split(' ');
        PedidoDeImpressao pedido;
        const bool formatoCerto =
            (partes.size() == 2 || partes.size() == 3) &&
            lerNumero(partes[1].toStdString(), pedido.paginas) &&
            (partes.size() == 2 ||
             lerNumero(QString(partes[2]).replace(',', '.').toStdString(), pedido.intervaloAntes));
        if (!formatoCerto) return "Linha inválida: \"" + linha + "\". Use: arquivo páginas [intervalo]";
        pedido.arquivo = partes[0].toStdString();
        const std::string invalido = validarPedido(pedido);
        if (!invalido.empty()) return "Linha inválida: \"" + linha + "\" (" + qtexto(invalido) + ")";
        pedidos.push_back(pedido);
    }
    if (pedidos.empty()) return "Informe pelo menos um arquivo.";
    return QString();
}

// [SO: THREAD] cada processo criado aqui vira uma thread PRODUTORA no núcleo.
bool novoProcesso(QWidget* pai, QString& nome, std::vector<PedidoDeImpressao>& pedidos) {
    Esqueleto e(pai, "Novo processo",
                "Um processo é uma thread que entrega arquivos ao spool e continua rodando. "
                "Uma linha por arquivo:  nome páginas [segundos antes de enviar]");
    auto* campoNome = new QLineEdit();
    campoNome->setPlaceholderText("ex.: Financeiro");
    auto* campoPedidos = new QPlainTextEdit("relatorio.pdf 30\nplanilha.xlsx 8 2\nfoto.png 2 1");
    campoPedidos->setMinimumHeight(120);
    e.formulario->addRow("Processo", campoNome);
    e.formulario->addRow("Arquivos", campoPedidos);
    std::vector<PedidoDeImpressao> lidos;
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, [&] {
        const QString erroNosPedidos = lerPedidos(campoPedidos->toPlainText(), lidos);
        if (!erroNosPedidos.isEmpty()) return e.mostrarErro(erroNosPedidos);
        const std::string invalido = validarProcesso(campoNome->text().trimmed().toStdString(), lidos);
        if (!invalido.empty()) return e.mostrarErro(qtexto(invalido));
        e.dialogo.accept();
    });
    if (e.dialogo.exec() != QDialog::Accepted) return false;
    nome = campoNome->text().trimmed();
    pedidos = lidos;
    return true;
}

bool carga(QWidget* pai, DadosDaCarga& dados) {
    Esqueleto e(pai, "Gerar carga",
                "Cria vários processos ao mesmo tempo (produtores concorrentes), "
                "cada um enviando trabalhos com páginas e intervalos sorteados.");
    auto* processos = campoInteiro(1, limites::CARGA_PROCESSOS, dados.processos);
    auto* trabalhos = campoInteiro(1, limites::CARGA_TRABALHOS, dados.trabalhosPorProcesso);
    auto* paginas = campoInteiro(1, limites::CARGA_PAGINAS, dados.maximoDePaginas);
    e.formulario->addRow("Processos", processos);
    e.formulario->addRow("Trabalhos por processo", trabalhos);
    e.formulario->addRow("Máximo de páginas", paginas);
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, &QDialog::accept);
    if (e.dialogo.exec() != QDialog::Accepted) return false;
    dados.processos = processos->value();
    dados.trabalhosPorProcesso = trabalhos->value();
    dados.maximoDePaginas = paginas->value();
    return true;
}

// Formulário com a Configuracao inteira (relógio, capacidade do spool, política, heartbeat...).
bool novaSimulacao(QWidget* pai, Configuracao& config, bool& montarDemonstracao) {
    Esqueleto e(pai, "Nova simulação",
                "A simulação atual é encerrada com segurança e uma nova começa com estes parâmetros. "
                "A velocidade do relógio fica fixa durante toda a simulação.");
    auto* relogio = campoDecimal(1.0, 5000.0, config.msReaisPorSegundoSimulado, 0, " ms por segundo simulado");
    auto* politica = new QComboBox();
    politica->addItem("FIFO (checkpoint)", static_cast<int>(PoliticaEscalonamento::FIFO));
    politica->addItem("SJF (experimental)", static_cast<int>(PoliticaEscalonamento::SJF_EXPERIMENTAL));
    politica->setCurrentIndex(config.politica == PoliticaEscalonamento::FIFO ? 0 : 1);
    auto* capacidade = campoInteiro(1, limites::CAPACIDADE_MAXIMA, config.capacidadeDoSpool);
    auto* espera = campoDecimal(0.0, 10000.0, config.esperaMaximaPorVaga, 1, " s (0 = rejeita na hora)");
    auto* limite = campoInteiro(0, 1000, config.limiteDeFalhas);
    limite->setSpecialValueText("sem limite");
    auto* intervalo = campoDecimal(0.1, 1000.0, config.intervaloHeartbeat, 1, " s");
    auto* degradado = campoDecimal(0.1, 1000.0, config.limiteDegradado, 1, " s");
    auto* timeout = campoDecimal(0.1, 5000.0, config.timeoutOffline, 1, " s");
    auto* recuperar = campoInteiro(1, 100, config.heartbeatsParaRecuperar);
    auto* demo = new QCheckBox("Montar a demonstração (2 workers, 3 impressoras, 3 processos)");
    demo->setChecked(montarDemonstracao);

    e.formulario->addRow("Relógio", relogio);
    e.formulario->addRow("Escalonamento", politica);
    e.formulario->addRow("Capacidade do spool", capacidade);
    e.formulario->addRow("Espera por vaga", espera);
    e.formulario->addRow("Limite de falhas (DLQ)", limite);
    e.formulario->addRow("Heartbeat a cada", intervalo);
    e.formulario->addRow("DEGRADED após", degradado);
    e.formulario->addRow("OFFLINE após", timeout);
    e.formulario->addRow("Heartbeats p/ recuperar", recuperar);
    e.formulario->addRow("", demo);
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, [&] {
        if (degradado->value() >= timeout->value()) {
            return e.mostrarErro("O atraso para DEGRADED precisa ser menor que o de OFFLINE.");
        }
        e.dialogo.accept();
    });
    if (e.dialogo.exec() != QDialog::Accepted) return false;
    config.msReaisPorSegundoSimulado = relogio->value();
    config.politica = static_cast<PoliticaEscalonamento>(politica->currentData().toInt());
    config.capacidadeDoSpool = capacidade->value();
    config.esperaMaximaPorVaga = espera->value();
    config.limiteDeFalhas = limite->value();
    config.intervaloHeartbeat = intervalo->value();
    config.limiteDegradado = degradado->value();
    config.timeoutOffline = timeout->value();
    config.heartbeatsParaRecuperar = recuperar->value();
    montarDemonstracao = demo->isChecked();
    return true;
}

bool confirmar(QWidget* pai, const QString& titulo, const QString& texto, const QString& textoDoBotao) {
    Esqueleto e(pai, titulo, texto);
    e.botoes->button(QDialogButtonBox::Ok)->setText(textoDoBotao);
    e.botoes->button(QDialogButtonBox::Ok)->setProperty("tipo", "perigo");
    QObject::connect(e.botoes, &QDialogButtonBox::accepted, &e.dialogo, &QDialog::accept);
    return e.dialogo.exec() == QDialog::Accepted;
}
}
