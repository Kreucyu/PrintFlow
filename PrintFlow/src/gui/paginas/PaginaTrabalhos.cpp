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

int tentativasDe(const TrabalhoImpressao& t) {
    bool emAndamentoOuFeito = t.estado == EstadoTrabalho::IMPRIMINDO || t.estado == EstadoTrabalho::CONCLUIDO;
    return t.interrupcoes + (emAndamentoOuFeito ? 1 : 0);
}
}  // namespace

PaginaTrabalhos::PaginaTrabalhos(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    botaoProcesso = criarBotao("+  Novo processo", "primario", this);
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

    auto* barra = new QHBoxLayout();
    barra->setSpacing(8);
    barra->addWidget(botaoProcesso);
    barra->addWidget(botaoCarga);
    barra->addSpacing(16);
    barra->addWidget(filtroDeEstado);
    barra->addWidget(busca);
    barra->addStretch();
    barra->addWidget(contador);

    lista = new Tabela({"ID", "Arquivo", "Processo", "Páginas", "Estado", "Impressora", "Chegada", "Início", "Conclusão",
                        "Espera", "Retorno", "Tentativas", "Falhas"},
                       this);
    lista->definirMensagemVazia("Nenhum trabalho. Crie um processo ou use \"Gerar carga\".");
    const int larguras[] = {56, 150, 100, 74, 100, 96, 86, 86, 92, 72, 72, 80, 60};
    for (int i = 0; i < 13; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(1);  // "Arquivo"

    processos = new Tabela({"ID", "Processo", "Estado", "Pedidos", "Enviados", "Rejeitados"}, this);
    processos->definirMensagemVazia("Nenhum processo criado ainda.");
    const int largurasDosProcessos[] = {56, 200, 120, 90, 90, 100};
    for (int i = 0; i < 6; i++) processos->definirLarguraDaColuna(i, largurasDosProcessos[i]);
    processos->definirColunaElastica(1);

    auto* painelProcessos = new QWidget(this);
    auto* layoutProcessos = new QVBoxLayout(painelProcessos);
    layoutProcessos->setContentsMargins(0, 6, 0, 0);
    layoutProcessos->addWidget(criarTituloDeSecao("Processos (threads produtoras)", painelProcessos));
    layoutProcessos->addWidget(processos, 1);

    auto* divisor = new QSplitter(Qt::Vertical, this);
    divisor->addWidget(lista);
    divisor->addWidget(painelProcessos);
    divisor->setStretchFactor(0, 3);
    divisor->setStretchFactor(1, 1);
    divisor->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
    layout->addLayout(barra);
    layout->addWidget(criarTextoFraco("Duplo clique em um trabalho para ver todos os detalhes e os eventos dele.", this));
    layout->addWidget(divisor, 1);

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

// =============================================================================
// Ações
// =============================================================================
int PaginaTrabalhos::criarProcesso(const QString& nome, const std::vector<PedidoDeImpressao>& pedidos) {
    const std::string nomeDoNucleo = nome.toStdString();
    return pedir(QString("Novo processo %1 (%2 arquivo(s))").arg(nome).arg(pedidos.size()),
                 [nomeDoNucleo, pedidos](PrintFlow& sistema) {
                     std::string motivo;
                     int id = sistema.criarProcesso(nomeDoNucleo, pedidos, &motivo);
                     return id > 0 ? ResultadoComando::sucesso(QString("processo #%1 criado").arg(id))
                                   : ResultadoComando::falha(qtexto(motivo));
                 });
}

int PaginaTrabalhos::gerarCarga(int quantidade, int trabalhosPorProcesso, int maximoDePaginas) {
    const std::string invalido = validarCarga(quantidade, trabalhosPorProcesso, maximoDePaginas);
    if (!invalido.empty()) {  // mesma regra da CLI; o erro aparece como o de qualquer comando
        return pedir("Gerar carga", [invalido](PrintFlow&) { return ResultadoComando::falha(qtexto(invalido)); });
    }
    // O sorteio acontece AQUI (na GUI); o comando só leva os pedidos prontos.
    std::uniform_int_distribution<int> sorteioDePaginas(1, std::max(1, maximoDePaginas));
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
                 [todos](PrintFlow& sistema) {
                     int criados = 0;
                     for (const auto& pedidos : todos) criados += sistema.criarProcesso("", pedidos) > 0 ? 1 : 0;
                     return criados > 0 ? ResultadoComando::sucesso(QString("%1 processos criados").arg(criados))
                                        : ResultadoComando::falha("nenhum processo foi aceito");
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
    contador->setText(QString("%1 de %2 trabalho(s)").arg(lista->quantidadeDeLinhas()).arg(trabalhos.size()));
}

// =============================================================================
// Desenho
// =============================================================================
void PaginaTrabalhos::atualizar(const PacoteDeEstado& pacote, const Historico& h) {
    historico = &h;

    // Junta os 4 lugares; a ordem garante que o estado mais avançado vence.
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
                           celulaTexto(nomeDoEstado(t.estado), tema::corDoTrabalho(t.estado), true),
                           celulaTexto(t.impressora.empty() ? QString("—") : qtexto(t.impressora)),
                           celulaNumero(t.chegada, qinstante(t.chegada)),
                           celulaNumero(t.inicio, qinstante(t.inicio)),
                           celulaNumero(t.fim, qinstante(t.fim)),
                           celulaNumero(t.tempoDeEspera(), qsegundos(t.tempoDeEspera())),
                           celulaNumero(concluido ? t.tempoDeRetorno() : -1.0, concluido ? qsegundos(t.tempoDeRetorno()) : QString("—")),
                           celulaNumero(tentativasDe(t), QString::number(tentativasDe(t))),
                           celulaNumero(t.falhas, QString::number(t.falhas), t.falhas > 0 ? tema::VERMELHO : QColor())}});
    }
    lista->atualizar(std::move(linhas));
    contador->setText(QString("%1 de %2 trabalho(s)").arg(lista->quantidadeDeLinhas()).arg(trabalhos.size()));

    std::vector<LinhaDaTabela> linhasDeProcessos;
    for (const FotoProcesso& processo : pacote.foto.processos) {
        QColor cor = processo.estado == EstadoProcesso::EXECUTANDO ? tema::VERDE : tema::TEXTO_FRACO;
        linhasDeProcessos.push_back({QString::number(processo.id),
                                     {celulaNumero(processo.id, QString::number(processo.id)),
                                      celulaTexto(qtexto(processo.nome), QColor(), true),
                                      celulaTexto(nomeDoEstado(processo.estado), cor, true),
                                      celulaNumero(processo.pedidos, QString::number(processo.pedidos)),
                                      celulaNumero(processo.enviados, QString::number(processo.enviados)),
                                      celulaNumero(processo.rejeitados, QString::number(processo.rejeitados),
                                                   processo.rejeitados > 0 ? tema::LARANJA : QColor())}});
    }
    processos->atualizar(std::move(linhasDeProcessos));

    const bool ativa = simulacaoAtiva();
    botaoProcesso->setEnabled(ativa);
    botaoCarga->setEnabled(ativa);
}

void PaginaTrabalhos::mostrarDetalhes(int idTrabalho) {
    const TrabalhoImpressao* t = nullptr;
    for (const TrabalhoImpressao& candidato : trabalhos) {
        if (candidato.id == idTrabalho) t = &candidato;
    }
    if (t == nullptr) return;

    QDialog dialogo(this);
    dialogo.setWindowTitle("Detalhes do trabalho " + qtrabalho(t->id));
    dialogo.resize(620, 620);
    auto* painel = new PainelDetalhes(QString(), &dialogo);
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
    std::vector<Evento> relacionados;
    if (historico != nullptr) {
        const std::string marca = nomeDoTrabalho(t->id);
        const auto& eventos = historico->eventos();
        for (auto it = eventos.rbegin(); it != eventos.rend() && relacionados.size() < 60; ++it) {
            // origem "J12", ou a interrupção (origem é a impressora; a mensagem começa com "J12 ")
            if (it->origem == marca || it->mensagem.rfind(marca + " ", 0) == 0) relacionados.push_back(*it);
        }
    }
    painel->definirEventos(relacionados);
    auto* botoes = new QDialogButtonBox(QDialogButtonBox::Close, &dialogo);
    botoes->button(QDialogButtonBox::Close)->setText("Fechar");
    connect(botoes, &QDialogButtonBox::rejected, &dialogo, &QDialog::reject);
    auto* layout = new QVBoxLayout(&dialogo);
    layout->addWidget(painel, 1);
    layout->addWidget(botoes);
    dialogo.exec();
}
