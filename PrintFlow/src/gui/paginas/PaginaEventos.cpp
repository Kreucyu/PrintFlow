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
        auto* chip = new QPushButton(nomeDaCategoria(categoria), this);
        chip->setCheckable(true);
        chip->setChecked(true);
        chip->setCursor(Qt::PointingHandCursor);
        const QString cor = tema::corDaCategoria(categoria).name();
        chip->setStyleSheet(QString("QPushButton { border-radius: 13px; padding: 4px 12px; }"
                                    "QPushButton:checked { background-color: %1; border-color: %1; color: #111217; font-weight: 600; }")
                                .arg(cor));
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
    const int larguras[] = {56, 112, 112, 104, 200, 130, 400};
    for (int i = 0; i < 7; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(6);  // "Mensagem"
    lista->definirFiltro([this](const LinhaDaTabela& linha) {
        if (categoriasVisiveis.count(linha.celulas[C_CATEGORIA].texto) == 0) return false;
        const QString termo = busca->text().trimmed();
        if (termo.isEmpty()) return true;
        return linha.celulas[C_ORIGEM].texto.contains(termo, Qt::CaseInsensitive) ||
               linha.celulas[C_MENSAGEM].texto.contains(termo, Qt::CaseInsensitive) ||
               linha.celulas[C_TIPO].texto.contains(termo, Qt::CaseInsensitive);
    });
    connect(busca, &QLineEdit::textChanged, this, [this] { aplicarFiltro(); });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(10);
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

void PaginaEventos::atualizar(const PacoteDeEstado&, const Historico& historico) {
    const auto& eventos = historico.eventos();
    long long ultimaSequencia = eventos.empty() ? 0 : eventos.back().sequencia;
    if (historico.idSimulacao() == simulacaoMostrada && ultimaSequencia == ultimaSequenciaMostrada) return;  // nada novo
    simulacaoMostrada = historico.idSimulacao();
    ultimaSequenciaMostrada = ultimaSequencia;
    totalDeEventos = eventos.size();
    perdidos = historico.eventosPerdidos();
    descartados = historico.eventosDescartados();

    std::vector<LinhaDaTabela> linhas;
    linhas.reserve(eventos.size());
    for (auto it = eventos.rbegin(); it != eventos.rend(); ++it) {  // mais recentes primeiro
        const Evento& e = *it;
        CategoriaEvento categoria = categoriaDoEvento(e.tipo);
        QString hora = e.dataHora.size() >= 19 ? qtexto(e.dataHora.substr(11, 12)) : qtexto(e.dataHora);
        linhas.push_back({QString::number(e.sequencia),
                          {celulaNumero(static_cast<double>(e.sequencia), QString::number(e.sequencia), tema::TEXTO_FRACO),
                           celulaTexto(hora, tema::TEXTO_FRACO),
                           celulaNumero(e.tempoSimulado, qinstante(e.tempoSimulado)),
                           celulaTexto(nomeDaCategoria(categoria), tema::corDaCategoria(categoria), true),
                           celulaTexto(nomeDoTipo(e.tipo)),
                           celulaTexto(qtexto(e.origem)),
                           celulaTexto(qtexto(e.mensagem))}});
    }
    lista->atualizar(std::move(linhas));
    if (seguir->isChecked()) lista->visao()->scrollToTop();
    aplicarFiltro();
}
