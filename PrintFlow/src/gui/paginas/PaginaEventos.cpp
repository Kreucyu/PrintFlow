// =====================================================================================================
// ARQUIVO: PaginaEventos.cpp
//
// O QUE É: a página "Eventos" (o log). Botões-filtro por categoria, busca por texto e "Seguir novos"
// (rola para o topo quando chega evento novo).
//
// CONCEITOS DE SO:
//   [SO: OBSERVABILIDADE] o log é como o "dmesg"/Visualizador de Eventos de um SO: cada evento tem um
//   número de SEQUÊNCIA crescente, o horário real e o tempo simulado. É por ele que se acompanha, na
//   apresentação, a ordem em que as threads fizeram as coisas.
//   Os buffers são limitados: o contador avisa quantos eventos antigos já foram descartados pelo núcleo
//   (buffer circular do Monitoramento) e pela GUI (Historico).
// =====================================================================================================
#include "gui/paginas/PaginaEventos.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/Tabela.hpp"

namespace {
enum ColunaDoEvento { C_SEQ, C_HORARIO, C_TEMPO, C_CATEGORIA, C_TIPO, C_ORIGEM, C_MENSAGEM };
}

PaginaEventos::PaginaEventos(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    auto* barra = new QHBoxLayout();
    barra->setSpacing(6);
    const CategoriaEvento categorias[] = {CategoriaEvento::TRABALHO, CategoriaEvento::IMPRESSORA, CategoriaEvento::WORKER,
                                          CategoriaEvento::FALHA, CategoriaEvento::RECUPERACAO, CategoriaEvento::PROCESSO,
                                          CategoriaEvento::SISTEMA};
    for (CategoriaEvento categoria : categorias) {
        auto* chip = criarBotao(nomeDaCategoria(categoria), "filtro", this);
        chip->setCheckable(true);
        chip->setChecked(true);
        categoriasVisiveis.insert(nomeDaCategoria(categoria));
        connect(chip, &QPushButton::toggled, this, [this, categoria](bool marcado) { mostrarCategoria(categoria, marcado); });
        chips.emplace_back(categoria, chip);
        barra->addWidget(chip);
    }
    barra->addSpacing(12);
    busca = new QLineEdit(this);
    busca->setPlaceholderText("Buscar (J12, Laser-A, worker-2, OFFLINE...)");
    busca->setClearButtonEnabled(true);
    busca->setMinimumWidth(260);
    barra->addWidget(busca, 1);
    seguir = new QCheckBox("Seguir novos", this);
    seguir->setChecked(true);
    barra->addWidget(seguir);

    contador = new QLabel(this);
    contador->setObjectName("TextoFraco");

    lista = new Tabela({"#", "Horário", "Tempo simulado", "Categoria", "Tipo", "Origem", "Mensagem"}, this);
    lista->definirMensagemVazia("Nenhum evento com esses filtros.");
    lista->definirColunas({56, 112, 112, 104, 200, 130, 400}, 6);
    lista->definirFiltro([this](const LinhaDaTabela& linha) {
        if (categoriasVisiveis.count(linha.celulas[C_CATEGORIA].texto) == 0) return false;
        const QString termo = busca->text().trimmed();
        if (termo.isEmpty()) return true;
        return linha.celulas[C_ORIGEM].texto.contains(termo, Qt::CaseInsensitive) ||
               linha.celulas[C_MENSAGEM].texto.contains(termo, Qt::CaseInsensitive) ||
               linha.celulas[C_TIPO].texto.contains(termo, Qt::CaseInsensitive);
    });
    connect(busca, &QLineEdit::textChanged, this, [this] { aplicarFiltro(); });

    auto* layout = criarLayout();
    layout->addLayout(barra);
    layout->addWidget(contador);
    layout->addWidget(lista, 1);
}

void PaginaEventos::mostrarCategoria(CategoriaEvento categoria, bool mostrar) {
    const QString nome = nomeDaCategoria(categoria);
    if (mostrar) categoriasVisiveis.insert(nome);
    else categoriasVisiveis.erase(nome);
    for (auto& [cat, chip] : chips) {
        if (cat == categoria && chip->isChecked() != mostrar) {
            const QSignalBlocker bloqueio(chip);
            chip->setChecked(mostrar);
        }
    }
    aplicarFiltro();
}

void PaginaEventos::aplicarFiltro() {
    lista->reaplicarFiltro();
    QString texto = QString("%1 evento(s) guardados · %2 visíveis com os filtros").arg(totalDeEventos).arg(lista->quantidadeDeLinhas());
    if (perdidos > 0) texto += QString(" · %1 evento(s) antigos já descartados pelo núcleo").arg(perdidos);
    if (descartados > 0) texto += QString(" · %1 evento(s) antigos descartados pela GUI").arg(descartados);
    contador->setText(texto);
}

// Os eventos vêm do Historico (não do pacote). Se nada mudou desde a última vez (mesma simulação e
// mesmo último número de sequência), não refaz a tabela: economiza trabalho a cada pacote.
void PaginaEventos::atualizar(const PacoteDeEstado&) {
    const auto& eventos = historico->eventos();
    long long ultimaSequencia = eventos.empty() ? 0 : eventos.back().sequencia;
    if (historico->idSimulacao() == simulacaoMostrada && ultimaSequencia == ultimaSequenciaMostrada) return;
    simulacaoMostrada = historico->idSimulacao();
    ultimaSequenciaMostrada = ultimaSequencia;
    totalDeEventos = eventos.size();
    perdidos = historico->eventosPerdidos();
    descartados = historico->eventosDescartados();

    std::vector<LinhaDaTabela> linhas;
    linhas.reserve(eventos.size());
    for (auto it = eventos.rbegin(); it != eventos.rend(); ++it) {
        const Evento& e = *it;
        CategoriaEvento categoria = categoriaDoEvento(e.tipo);
        QString hora = e.dataHora.size() >= 19 ? qtexto(e.dataHora.substr(11, 12)) : qtexto(e.dataHora);
        linhas.push_back({QString::number(e.sequencia),
                          {celulaInteiro(e.sequencia, tema::TEXTO_FRACO),
                           celulaTexto(hora, tema::TEXTO_FRACO),
                           celulaNumero(e.tempoSimulado, qinstante(e.tempoSimulado)),
                           celulaTexto(nomeDaCategoria(categoria), tema::corDaCategoria(categoria)),
                           celulaTexto(nomeDoTipo(e.tipo)),
                           celulaTexto(qtexto(e.origem)),
                           celulaTexto(qtexto(e.mensagem))}});
    }
    lista->atualizar(std::move(linhas));
    if (seguir->isChecked()) lista->visao()->scrollToTop();
    aplicarFiltro();
}
