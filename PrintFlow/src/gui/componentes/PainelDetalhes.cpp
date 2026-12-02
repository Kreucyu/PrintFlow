// =====================================================================================================
// ARQUIVO: PainelDetalhes.cpp
//
// O QUE É: a montagem e a atualização do painel de detalhes (ver PainelDetalhes.hpp). Os rótulos dos
// campos são criados uma vez e reaproveitados a cada pacote (criar e apagar widgets 4 vezes por segundo
// deixaria a tela piscando). Só aparência, roda na thread da GUI.
// =====================================================================================================
#include "gui/componentes/PainelDetalhes.hpp"

#include <QGridLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"

PainelDetalhes::PainelDetalhes(QWidget* pai) : QFrame(pai) {
    setObjectName("Painel");
    setMinimumWidth(300);

    conteudo = new QWidget();
    conteudo->setObjectName("Transparente");
    titulo = new QLabel(conteudo);
    titulo->setObjectName("TituloDeSecao");
    estado = new QLabel(conteudo);
    estado->setObjectName("TextoForte");
    grade = new QGridLayout();
    grade->setHorizontalSpacing(14);
    grade->setVerticalSpacing(6);
    extra = new QVBoxLayout();
    auto* tituloEventos = new QLabel("Eventos recentes", conteudo);
    tituloEventos->setObjectName("TituloDeSecao");
    eventos = new QPlainTextEdit(conteudo);
    eventos->setReadOnly(true);
    eventos->setMinimumHeight(90);

    auto* layoutConteudo = new QVBoxLayout(conteudo);
    layoutConteudo->setContentsMargins(16, 14, 16, 14);
    layoutConteudo->setSpacing(10);
    layoutConteudo->addWidget(titulo);
    layoutConteudo->addWidget(estado);
    layoutConteudo->addLayout(grade);
    layoutConteudo->addLayout(extra);
    layoutConteudo->addWidget(tituloEventos);
    layoutConteudo->addWidget(eventos, 1);

    auto* rolagem = new QScrollArea(this);
    rolagem->setObjectName("Transparente");
    rolagem->viewport()->setObjectName("Transparente");
    rolagem->setFrameShape(QFrame::NoFrame);
    rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rolagem->setWidgetResizable(true);
    rolagem->setWidget(conteudo);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->addWidget(rolagem);
    hide();
}

void PainelDetalhes::mostrarVazio() {
    hide();
}

void PainelDetalhes::definirCabecalho(const QString& texto, const QString& textoEstado, const QColor& cor) {
    show();
    titulo->setText(texto);
    estado->setText("●  " + textoEstado);
    tema::colorirTexto(estado, cor);
}

void PainelDetalhes::definirCampos(const std::vector<std::pair<QString, QString>>& campos) {
    while (linhas.size() < campos.size()) {
        int linha = static_cast<int>(linhas.size());
        auto* nome = new QLabel(conteudo);
        nome->setObjectName("TextoFraco");
        auto* valor = new QLabel(conteudo);
        valor->setTextInteractionFlags(Qt::TextSelectableByMouse);
        valor->setWordWrap(true);
        grade->addWidget(nome, linha, 0, Qt::AlignTop);
        grade->addWidget(valor, linha, 1);
        linhas.emplace_back(nome, valor);
    }
    while (linhas.size() > campos.size()) {
        delete linhas.back().first;
        delete linhas.back().second;
        linhas.pop_back();
    }
    for (size_t i = 0; i < campos.size(); i++) {
        linhas[i].first->setText(campos[i].first);
        linhas[i].second->setText(campos[i].second);
    }
    grade->setColumnStretch(1, 1);
}

void PainelDetalhes::definirEventos(const std::vector<Evento>& lista) {
    QString texto;
    for (const Evento& evento : lista) {
        texto += QString("%1  %2\n      %3\n")
                     .arg(qinstante(evento.tempoSimulado), -14)
                     .arg(QString::fromLatin1(nomeDoTipo(evento.tipo)))
                     .arg(qtexto(evento.mensagem));
    }
    if (texto.isEmpty()) texto = "(nenhum evento recente)";
    if (texto != textoDosEventos) {
        textoDosEventos = texto;
        eventos->setPlainText(texto);
    }
}
