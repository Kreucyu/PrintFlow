// =====================================================================================================
// ARQUIVO: Tema.hpp
//
// O QUE É: as cores da interface gráfica e as funções que dizem "qual cor usar para cada estado"
// (worker ONLINE = verde, impressora COM_FALHA = vermelho etc.). É só aparência: nada de SO aqui, a não
// ser que as cores mostram os ESTADOS das máquinas de estado do núcleo.
// =====================================================================================================
#pragma once

#include <QColor>
#include <QString>

#include "modelos/Impressora.hpp"
#include "modelos/Worker.hpp"
#include "monitoramento/Metricas.hpp"
#include "monitoramento/Monitoramento.hpp"

class QApplication;
class QLabel;

namespace tema {
// Paleta (cores em hexadecimal RGB, como no CSS: 0x11, 0x12, 0x17 = #111217).
inline const QColor FUNDO = QColor(0x11, 0x12, 0x17);
inline const QColor PAINEL = QColor(0x18, 0x1b, 0x1f);
inline const QColor PAINEL_ELEVADO = QColor(0x22, 0x25, 0x2b);
inline const QColor BORDA = QColor(0x2c, 0x30, 0x37);
inline const QColor TEXTO = QColor(0xd8, 0xd9, 0xe0);
inline const QColor TEXTO_FRACO = QColor(0x8e, 0x90, 0x9e);
inline const QColor AZUL = QColor(0x57, 0x94, 0xf2);
inline const QColor CIANO = QColor(0x4f, 0xc3, 0xf7);
inline const QColor VERDE = QColor(0x73, 0xbf, 0x69);
inline const QColor AMARELO = QColor(0xdd, 0xb6, 0x4a);
inline const QColor LARANJA = QColor(0xe0, 0x8a, 0x3c);
inline const QColor VERMELHO = QColor(0xe5, 0x53, 0x4b);
inline const QColor ROXO = QColor(0xb8, 0x77, 0xd9);
inline const QColor CINZA = QColor(0x6e, 0x73, 0x80);

void aplicar(QApplication& aplicacao);                 // aplica o tema escuro no programa inteiro
void colorirTexto(QLabel* rotulo, const QColor& cor);  // muda a cor de um texto

// Cor de cada estado (as mesmas cores aparecem em todas as páginas).
QColor corDoWorker(EstadoWorker estado);
QColor corDaImpressora(EstadoImpressora estado);
QColor corDoTrabalho(EstadoTrabalho estado);
QColor corDaSaude(SaudeGeral saude);
QColor corDaCategoria(CategoriaEvento categoria);
}
