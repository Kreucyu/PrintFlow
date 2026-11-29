#include "gui/Tema.hpp"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace tema {

namespace {

// Folha de estilo (QSS, parecido com CSS). Os nomes depois de '#' são os
// objectName dados aos widgets; [tipo="..."] são propriedades dinâmicas.
const char* const FOLHA_DE_ESTILO = R"QSS(
QWidget { background-color: #111217; color: #d8d9e0; font-size: 10pt; }
QToolTip { background-color: #22252b; color: #d8d9e0; border: 1px solid #2c3037; padding: 6px; }

#BarraLateral { background-color: #181b1f; border-right: 1px solid #2c3037; }
#BarraLateral QLabel { background: transparent; }
#Logo { font-size: 17pt; font-weight: 700; color: #ffffff; }
#SubtituloLogo { color: #8e909e; font-size: 9pt; }
#Navegacao { background: transparent; border: none; outline: 0; font-size: 10.5pt; }
#Navegacao::item { padding: 9px 14px; margin: 1px 8px; border-radius: 6px; color: #c7c8d1; }
#Navegacao::item:hover { background-color: #22252b; }
#Navegacao::item:selected { background-color: #1f3a66; color: #ffffff; }

#BarraSuperior { background-color: #111217; border-bottom: 1px solid #2c3037; }
#TituloDaPagina { font-size: 15pt; font-weight: 600; color: #ffffff; background: transparent; }
#InfoDaSimulacao { color: #8e909e; background: transparent; }
#IndicadorDeComando { color: #5794f2; background: transparent; }

#Painel, #Cartao { background-color: #181b1f; border: 1px solid #2c3037; border-radius: 8px; }
#Painel QLabel, #Cartao QLabel { background: transparent; }
#TituloDoCartao { color: #8e909e; font-size: 8.5pt; font-weight: 600; }
#ValorDoCartao { color: #ffffff; font-size: 20pt; font-weight: 600; }
#DetalheDoCartao { color: #8e909e; font-size: 8.5pt; }
#TituloDeSecao { color: #ffffff; font-size: 11pt; font-weight: 600; background: transparent; }
#TextoFraco { color: #8e909e; background: transparent; }
#Faixa { background-color: #181b1f; border: 1px solid #2c3037; border-radius: 8px; }

QPushButton { background-color: #22252b; border: 1px solid #343842; border-radius: 6px; padding: 6px 14px; color: #d8d9e0; }
QPushButton:hover { background-color: #2a2e36; border-color: #4a505c; }
QPushButton:pressed { background-color: #1c1f24; }
QPushButton:disabled { color: #5b5f6a; border-color: #2a2d33; background-color: #1a1c20; }
QPushButton[tipo="primario"] { background-color: #3d71d9; border-color: #3d71d9; color: #ffffff; }
QPushButton[tipo="primario"]:hover { background-color: #4a80ea; }
QPushButton[tipo="perigo"] { background-color: #3a1d22; border-color: #7a2a35; color: #ff8a98; }
QPushButton[tipo="perigo"]:hover { background-color: #4a2229; }
QPushButton[tipo="primario"]:disabled, QPushButton[tipo="perigo"]:disabled { background-color: #1a1c20; border-color: #2a2d33; color: #5b5f6a; }

QTableView { background-color: #181b1f; alternate-background-color: #1c1f24; border: 1px solid #2c3037;
             border-radius: 8px; gridline-color: #2c3037; selection-background-color: #1f3a66; selection-color: #ffffff; }
QTableView::item { padding: 4px 8px; border: none; }
QHeaderView::section { background-color: #1f2228; color: #8e909e; border: none; border-bottom: 1px solid #2c3037;
                       padding: 7px 8px; font-weight: 600; font-size: 9pt; }
QTableCornerButton::section { background-color: #1f2228; border: none; }

QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit {
    background-color: #0d0e12; border: 1px solid #343842; border-radius: 6px; padding: 5px 8px; color: #d8d9e0;
    selection-background-color: #3d71d9; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus, QPlainTextEdit:focus { border-color: #3d71d9; }
QComboBox QAbstractItemView { background-color: #22252b; border: 1px solid #343842; selection-background-color: #1f3a66; }
QPlainTextEdit { font-family: Consolas, "Cascadia Mono", monospace; font-size: 9.5pt; }
QCheckBox { background: transparent; spacing: 6px; }

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #343842; border-radius: 4px; min-height: 30px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: #343842; border-radius: 4px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QScrollArea { border: none; }

QProgressBar { background-color: #22252b; border: none; border-radius: 3px; max-height: 6px; }
QProgressBar::chunk { background-color: #5794f2; border-radius: 3px; }
QStatusBar { background-color: #181b1f; border-top: 1px solid #2c3037; color: #8e909e; }
QStatusBar QLabel { background: transparent; }
QSplitter::handle { background-color: #111217; }
QDialog { background-color: #181b1f; }
QMessageBox { background-color: #181b1f; }
#Sobreposicao { background-color: rgba(10, 11, 14, 215); }
#Sobreposicao QLabel { background: transparent; color: #ffffff; font-size: 13pt; }
)QSS";

}  // namespace

void aplicar(QApplication& aplicacao) {
    aplicacao.setStyle(QStyleFactory::create("Fusion"));  // mesmo visual em qualquer Windows

    QPalette paleta;
    paleta.setColor(QPalette::Window, FUNDO);
    paleta.setColor(QPalette::WindowText, TEXTO);
    paleta.setColor(QPalette::Base, PAINEL);
    paleta.setColor(QPalette::AlternateBase, PAINEL_ELEVADO);
    paleta.setColor(QPalette::Text, TEXTO);
    paleta.setColor(QPalette::Button, PAINEL_ELEVADO);
    paleta.setColor(QPalette::ButtonText, TEXTO);
    paleta.setColor(QPalette::Highlight, QColor(0x1f, 0x3a, 0x66));
    paleta.setColor(QPalette::HighlightedText, Qt::white);
    paleta.setColor(QPalette::ToolTipBase, PAINEL_ELEVADO);
    paleta.setColor(QPalette::ToolTipText, TEXTO);
    paleta.setColor(QPalette::PlaceholderText, TEXTO_FRACO);
    aplicacao.setPalette(paleta);

    QFont fonte("Segoe UI");
    fonte.setPointSizeF(10.0);
    aplicacao.setFont(fonte);
    aplicacao.setStyleSheet(FOLHA_DE_ESTILO);
}

QColor corDoWorker(EstadoWorker estado) {
    switch (estado) {
        case EstadoWorker::ONLINE:     return VERDE;
        case EstadoWorker::DEGRADED:   return AMARELO;
        case EstadoWorker::OFFLINE:    return VERMELHO;
        case EstadoWorker::RECOVERING: return CIANO;
    }
    return CINZA;
}

QColor corDaImpressora(EstadoImpressora estado) {
    switch (estado) {
        case EstadoImpressora::DISPONIVEL: return VERDE;
        case EstadoImpressora::IMPRIMINDO: return AZUL;
        case EstadoImpressora::COM_FALHA:  return VERMELHO;
        case EstadoImpressora::ENCERRANDO: return LARANJA;
    }
    return CINZA;
}

QColor corDoTrabalho(EstadoTrabalho estado) {
    switch (estado) {
        case EstadoTrabalho::PRONTO:     return AMARELO;
        case EstadoTrabalho::IMPRIMINDO: return AZUL;
        case EstadoTrabalho::CONCLUIDO:  return VERDE;
        case EstadoTrabalho::FALHOU:     return VERMELHO;
    }
    return CINZA;
}

QColor corDaSaude(SaudeGeral saude) {
    switch (saude) {
        case SaudeGeral::OPERANDO:  return VERDE;
        case SaudeGeral::DEGRADADO: return AMARELO;
        case SaudeGeral::OFFLINE:   return VERMELHO;
    }
    return CINZA;
}

QColor corDaCategoria(CategoriaEvento categoria) {
    switch (categoria) {
        case CategoriaEvento::TRABALHO:    return AZUL;
        case CategoriaEvento::IMPRESSORA:  return CIANO;
        case CategoriaEvento::WORKER:      return ROXO;
        case CategoriaEvento::FALHA:       return VERMELHO;
        case CategoriaEvento::RECUPERACAO: return VERDE;
        case CategoriaEvento::PROCESSO:    return CINZA;
        case CategoriaEvento::SISTEMA:     return TEXTO;
    }
    return CINZA;
}

QColor corDaSerie(int indice) {
    static const QColor cores[] = {AZUL, VERDE, LARANJA, ROXO, CIANO, AMARELO, VERMELHO,
                                   QColor(0xff, 0x7d, 0xb5), QColor(0x8a, 0xb8, 0xff)};
    const int quantidade = static_cast<int>(sizeof(cores) / sizeof(cores[0]));
    return cores[((indice % quantidade) + quantidade) % quantidade];
}

}  // namespace tema
