// =====================================================================================================
// ARQUIVO: PaginaTrabalhos.cpp
//
// O QUE É: a página "Trabalhos": todos os trabalhos (em qualquer estado) com filtro e busca, e embaixo
// a lista de processos. Botões: "Novo processo" e "Gerar carga" (vários processos aleatórios).
//
// CONCEITOS DE SO:
//   [SO: THREAD] / [SO: PRODUTOR-CONSUMIDOR] cada processo criado aqui é uma thread PRODUTORA no núcleo:
//   ela entrega seus pedidos ao spool (um de cada vez, com o intervalo pedido) e termina.
//   [SO: PCB] cada linha da tabela mostra o "bloco de controle" do trabalho: estado, impressora, chegada,
//   início, conclusão, espera, retorno, tentativas e falhas.
//   [SO: ESCALONAMENTO] "Espera" (tempo em PRONTO) e "Retorno" (chegada até conclusão, o turnaround)
//   são as métricas clássicas para avaliar um escalonador.
// =====================================================================================================
#include "gui/paginas/PaginaTrabalhos.hpp"

#include <algorithm>
#include <map>

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/PainelDetalhes.hpp"
#include "gui/componentes/Tabela.hpp"
#include "gui/dialogos/Dialogos.hpp"
#include "nucleo/Validacao.hpp"

namespace {
enum ColunaDoTrabalho { C_ID, C_ARQUIVO, C_PROCESSO, C_PAGINAS, C_ESTADO };

// Tentativas = quantas vezes o trabalho já foi para uma impressora: cada interrupção conta uma, mais a
// tentativa atual (se está imprimindo) ou a que deu certo (se concluiu).
int tentativasDe(const TrabalhoImpressao& t) {
    bool emAndamentoOuFeito = t.estado == EstadoTrabalho::IMPRIMINDO || t.estado == EstadoTrabalho::CONCLUIDO;
    return t.interrupcoes + (emAndamentoOuFeito ? 1 : 0);
}
}

PaginaTrabalhos::PaginaTrabalhos(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoProcesso = criarBotao("Novo processo", "primario", this);
    botaoCarga = criarBotao("Gerar carga", "", this);
    filtroDeEstado = new QComboBox(this);
    filtroDeEstado->addItem("Todos os estados", "");
    for (EstadoTrabalho estado : {EstadoTrabalho::PRONTO, EstadoTrabalho::IMPRIMINDO, EstadoTrabalho::CONCLUIDO, EstadoTrabalho::FALHOU}) {
        filtroDeEstado->addItem(nomeDoEstado(estado), nomeDoEstado(estado));
    }
    busca = new QLineEdit(this);
    busca->setPlaceholderText("Buscar por ID (J12), arquivo ou processo...");
    busca->setClearButtonEnabled(true);
    busca->setMinimumWidth(280);
    contador = new QLabel(this);
    contador->setObjectName("TextoFraco");

    auto* barra = criarBarra({botaoProcesso, botaoCarga});
    barra->addSpacing(16);
    barra->addWidget(filtroDeEstado);
    barra->addWidget(busca);
    barra->addStretch();
    barra->addWidget(contador);

    lista = new Tabela({"ID", "Arquivo", "Processo", "Páginas", "Estado", "Impressora", "Chegada", "Início", "Conclusão",
                        "Espera", "Retorno", "Tentativas", "Falhas"},
                       this);
    lista->definirMensagemVazia("Nenhum trabalho. Crie um processo ou use \"Gerar carga\".");
    lista->definirColunas({56, 150, 100, 74, 100, 96, 86, 86, 92, 72, 72, 80, 60}, 1);

    processos = new Tabela({"ID", "Processo", "Estado", "Pedidos", "Enviados", "Rejeitados"}, this);
    processos->definirMensagemVazia("Nenhum processo criado ainda.");
    processos->definirColunas({56, 200, 120, 90, 90, 100}, 1);

    auto* painelProcessos = new QWidget(this);
    auto* layoutProcessos = new QVBoxLayout(painelProcessos);
    layoutProcessos->setContentsMargins(0, 6, 0, 0);
    layoutProcessos->addWidget(criarTituloDeSecao("Processos (threads produtoras)", painelProcessos));
    layoutProcessos->addWidget(processos, 1);

    auto* divisor = criarDivisor(Qt::Vertical, lista, painelProcessos);

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco("Duplo clique em um trabalho para ver todos os detalhes e os eventos dele.", this));
    layout->addWidget(divisor, 1);

    // Filtro da tabela: por estado (combo) e por texto (id "J12", arquivo ou processo).
    lista->definirFiltro([this](const LinhaDaTabela& linha) {
        const QString estado = filtroDeEstado->currentData().toString();
        if (!estado.isEmpty() && linha.celulas[C_ESTADO].texto != estado) return false;
        const QString termo = busca->text().trimmed();
        if (termo.isEmpty()) return true;
        QString semJ = termo;
        if (semJ.startsWith('J', Qt::CaseInsensitive)) semJ = semJ.mid(1);
        if (linha.chave == semJ) return true;
        return linha.celulas[C_ARQUIVO].texto.contains(termo, Qt::CaseInsensitive) ||
               linha.celulas[C_PROCESSO].texto.contains(termo, Qt::CaseInsensitive);
    });
    connect(filtroDeEstado, &QComboBox::currentIndexChanged, this, [this] { aplicarFiltro(); });
    connect(busca, &QLineEdit::textChanged, this, [this] { aplicarFiltro(); });
    connect(lista, &Tabela::linhaAtivada, this, [this](const QString& chave) { mostrarDetalhes(chave.toInt()); });

    connect(botaoProcesso, &QPushButton::clicked, this, [this] {
        QString nome;
        std::vector<PedidoDeImpressao> pedidos;
        if (dialogos::novoProcesso(this, nome, pedidos)) criarProcesso(nome, pedidos);
    });
    connect(botaoCarga, &QPushButton::clicked, this, [this] {
        dialogos::DadosDaCarga dados;
        if (dialogos::carga(this, dados)) gerarCarga(dados.processos, dados.trabalhosPorProcesso, dados.maximoDePaginas);
    });
}

// [SO: THREAD] O comando enviado ao Executor chama sistema.criarProcesso, que cria uma thread produtora.
int PaginaTrabalhos::criarProcesso(const QString& nome, const std::vector<PedidoDeImpressao>& pedidos) {
    return pedir(QString("Novo processo %1 (%2 arquivo(s))").arg(nome).arg(pedidos.size()),
                 [nomeDoNucleo = nome.toStdString(), pedidos](PrintFlow& sistema) {
                     const int id = sistema.criarProcesso(nomeDoNucleo, pedidos);
                     if (id > 0) return ResultadoComando::sucesso(QString("processo #%1 criado").arg(id));
                     return ResultadoComando::falha(qtexto(validarProcesso(nomeDoNucleo, pedidos)));
                 });
}

// Sorteia os pedidos AQUI (na thread da GUI) e manda tudo pronto num único comando, que cria
// "quantidade" threads produtoras de uma vez (muitos produtores concorrentes no spool).
int PaginaTrabalhos::gerarCarga(int quantidade, int trabalhosPorProcesso, int maximoDePaginas) {
    std::uniform_int_distribution<int> sorteioDePaginas(1, maximoDePaginas);
    std::uniform_real_distribution<double> sorteioDeIntervalo(0.0, 2.0);
    std::vector<std::vector<PedidoDeImpressao>> todos;
    for (int p = 0; p < quantidade; p++) {
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= trabalhosPorProcesso; k++) {
            pedidos.push_back({"carga_" + std::to_string(k) + ".pdf", sorteioDePaginas(sorteio), sorteioDeIntervalo(sorteio)});
        }
        todos.push_back(std::move(pedidos));
    }
    return pedir(QString("Gerar carga: %1 processos × %2 trabalhos").arg(quantidade).arg(trabalhosPorProcesso),
                 QString("%1 processos criados").arg(quantidade), "nem todos os processos foram aceitos",
                 [todos](PrintFlow& sistema) {
                     return std::all_of(todos.begin(), todos.end(),
                                        [&](const auto& pedidos) { return sistema.criarProcesso("", pedidos) > 0; });
                 });
}

void PaginaTrabalhos::filtrar(const QString& estado, const QString& termo) {
    int indice = filtroDeEstado->findData(estado);
    filtroDeEstado->setCurrentIndex(indice < 0 ? 0 : indice);
    busca->setText(termo);
    aplicarFiltro();
}

void PaginaTrabalhos::aplicarFiltro() {
    lista->reaplicarFiltro();
    atualizarContador();
}

void PaginaTrabalhos::atualizarContador() {
    contador->setText(QString("%1 de %2 trabalho(s)").arg(lista->quantidadeDeLinhas()).arg(trabalhos.size()));
}

void PaginaTrabalhos::atualizar(const PacoteDeEstado& pacote) {
    std::map<int, TrabalhoImpressao> porId;
    for (const TrabalhoImpressao& t : pacote.foto.spooler.fila) porId[t.id] = t;
    for (const FotoWorker& w : pacote.foto.workers) {
        for (const FotoImpressora& i : w.impressoras) {
            if (i.trabalho.has_value()) porId[i.trabalho->id] = *i.trabalho;
        }
    }
    for (const TrabalhoImpressao& t : pacote.foto.spooler.concluidos) porId[t.id] = t;
    for (const TrabalhoImpressao& t : pacote.foto.spooler.dlq) porId[t.id] = t;

    trabalhos.clear();
    std::vector<LinhaDaTabela> linhas;
    for (const auto& [id, t] : porId) {
        trabalhos.push_back(t);
        const bool concluido = t.estado == EstadoTrabalho::CONCLUIDO;
        linhas.push_back({QString::number(id),
                          {celulaNumero(id, qtrabalho(id)),
                           celulaTexto(qtexto(t.nomeArquivo), QColor(), true),
                           celulaTexto(qtexto(t.nomeProcesso)),
                           celulaNumero(t.totalPaginas, QString("%1/%2").arg(t.paginasImpressas()).arg(t.totalPaginas)),
                           celulaTexto(nomeDoEstado(t.estado), tema::corDoTrabalho(t.estado)),
                           celulaTexto(t.impressora.empty() ? QString("—") : qtexto(t.impressora)),
                           celulaNumero(t.chegada, qinstante(t.chegada)),
                           celulaNumero(t.inicio, qinstante(t.inicio)),
                           celulaNumero(t.fim, qinstante(t.fim)),
                           celulaNumero(t.tempoDeEspera(), qsegundos(t.tempoDeEspera())),
                           celulaNumero(concluido ? t.tempoDeRetorno() : -1.0, concluido ? qsegundos(t.tempoDeRetorno()) : QString("—")),
                           celulaInteiro(tentativasDe(t)),
                           celulaInteiro(t.falhas, t.falhas > 0 ? tema::VERMELHO : QColor())}});
    }
    lista->atualizar(std::move(linhas));
    atualizarContador();

    std::vector<LinhaDaTabela> linhasDeProcessos;
    for (const FotoProcesso& processo : pacote.foto.processos) {
        QColor cor = processo.estado == EstadoProcesso::EXECUTANDO ? tema::VERDE : tema::TEXTO_FRACO;
        linhasDeProcessos.push_back({QString::number(processo.id),
                                     {celulaInteiro(processo.id),
                                      celulaTexto(qtexto(processo.nome), QColor(), true),
                                      celulaTexto(nomeDoEstado(processo.estado), cor),
                                      celulaInteiro(processo.pedidos),
                                      celulaInteiro(processo.enviados),
                                      celulaInteiro(processo.rejeitados,
                                                    processo.rejeitados > 0 ? tema::LARANJA : QColor())}});
    }
    processos->atualizar(std::move(linhasDeProcessos));

    const bool ativa = simulacaoAtiva();
    botaoProcesso->setEnabled(ativa);
    botaoCarga->setEnabled(ativa);
}

void PaginaTrabalhos::mostrarDetalhes(int idTrabalho) {
    const auto t = std::find_if(trabalhos.begin(), trabalhos.end(),
                                [&](const TrabalhoImpressao& candidato) { return candidato.id == idTrabalho; });
    if (t == trabalhos.end()) return;

    QDialog dialogo(this);
    dialogo.setWindowTitle("Detalhes do trabalho " + qtrabalho(t->id));
    dialogo.resize(620, 620);
    auto* painel = new PainelDetalhes(&dialogo);
    painel->definirCabecalho(qtrabalho(t->id) + "  " + qtexto(t->nomeArquivo), nomeDoEstado(t->estado),
                             tema::corDoTrabalho(t->estado));
    painel->definirCampos({
        {"Processo", QString("#%1 %2").arg(t->idProcesso).arg(qtexto(t->nomeProcesso))},
        {"Páginas", QString("%1 confirmadas de %2 (faltam %3)").arg(t->paginasImpressas()).arg(t->totalPaginas).arg(t->paginasRestantes)},
        {"Impressora", t->impressora.empty() ? QString("—") : qtexto(t->impressora)},
        {"Chegada / início / fim", qinstante(t->chegada) + "  ·  " + qinstante(t->inicio) + "  ·  " + qinstante(t->fim)},
        {"Espera acumulada", qsegundos(t->tempoDeEspera()) + " (todos os períodos em PRONTO)"},
        {"Retorno", t->estado == EstadoTrabalho::CONCLUIDO ? qsegundos(t->tempoDeRetorno()) : QString("— (ainda não concluído)")},
        {"Tentativas / interrupções / falhas",
         QString("%1 / %2 / %3").arg(tentativasDe(*t)).arg(t->interrupcoes).arg(t->falhas)},
        {"Motivo da falha", t->motivoDaFalha.empty() ? QString("—") : qtexto(t->motivoDaFalha)},
    });
    painel->definirEventos(historico->eventosDoTrabalho(t->id));
    auto* botoes = new QDialogButtonBox(QDialogButtonBox::Close, &dialogo);
    botoes->button(QDialogButtonBox::Close)->setText("Fechar");
    connect(botoes, &QDialogButtonBox::rejected, &dialogo, &QDialog::reject);
    auto* layout = new QVBoxLayout(&dialogo);
    layout->addWidget(painel, 1);
    layout->addWidget(botoes);
    dialogo.exec();
}
