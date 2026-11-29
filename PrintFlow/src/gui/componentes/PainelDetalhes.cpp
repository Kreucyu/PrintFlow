#include "gui/componentes/PainelDetalhes.hpp"

#include <QGridLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"

PainelDetalhes::PainelDetalhes(const QString& mensagemQuandoVazio, QWidget* pai) : QFrame(pai) {
    setObjectName("Painel");
    setMinimumWidth(300);

    mensagemVazio = new QLabel(mensagemQuandoVazio, this);
    mensagemVazio->setObjectName("TextoFraco");
    mensagemVazio->setAlignment(Qt::AlignCenter);
    mensagemVazio->setWordWrap(true);

    conteudo = new QWidget(this);
    conteudo->setStyleSheet("background: transparent;");
    titulo = new QLabel(conteudo);
    titulo->setObjectName("TituloDeSecao");
    titulo->setStyleSheet("font-size: 14pt;");
    estado = new QLabel(conteudo);
    grade = new QGridLayout();
    grade->setHorizontalSpacing(14);
    grade->setVerticalSpacing(6);
    extra = new QVBoxLayout();
    auto* tituloEventos = new QLabel("EVENTOS RECENTES", conteudo);
    tituloEventos->setObjectName("TituloDoCartao");
    eventos = new QPlainTextEdit(conteudo);
    eventos->setReadOnly(true);
    eventos->setMinimumHeight(120);

    auto* layoutConteudo = new QVBoxLayout(conteudo);
    layoutConteudo->setContentsMargins(0, 0, 0, 0);
    layoutConteudo->setSpacing(10);
    layoutConteudo->addWidget(titulo);
    layoutConteudo->addWidget(estado);
    layoutConteudo->addLayout(grade);
    layoutConteudo->addLayout(extra);
    layoutConteudo->addWidget(tituloEventos);
    layoutConteudo->addWidget(eventos, 1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->addWidget(mensagemVazio, 1);
    layout->addWidget(conteudo, 1);
    mostrarVazio();
}

void PainelDetalhes::mostrarVazio() {
    conteudo->hide();
    mensagemVazio->show();
}

void PainelDetalhes::definirCabecalho(const QString& texto, const QString& textoEstado, const QColor& cor) {
    mensagemVazio->hide();
    conteudo->show();
    titulo->setText(texto);
    estado->setText("●  " + textoEstado);
    estado->setStyleSheet(QString("color: %1; font-weight: 600;").arg(cor.name()));
}

void PainelDetalhes::definirCampos(const std::vector<std::pair<QString, QString>>& campos) {
    // Reaproveita os rótulos já criados; só cria/remove quando o número muda.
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
    if (texto != textoDosEventos) {  // só troca o texto se mudou (não perde a rolagem à toa)
        textoDosEventos = texto;
        eventos->setPlainText(texto);
    }
}
