#pragma once
// =============================================================================
// Tema — cores e estilo visual da GUI (tema escuro inspirado no Grafana).
//
// Uma cor para cada significado, sempre a mesma em todas as telas:
//   verde = saudável/disponível/concluído   azul/ciano = em andamento
//   amarelo/laranja = atenção/degradado     vermelho = falha
// Só apresentação: nada aqui conhece threads ou o núcleo.
// =============================================================================
#include <QColor>
#include <QString>

#include "modelos/Impressora.hpp"
#include "modelos/Worker.hpp"
#include "monitoramento/Metricas.hpp"
#include "monitoramento/Monitoramento.hpp"

class QApplication;

namespace tema {

inline const QColor FUNDO = QColor(0x11, 0x12, 0x17);
inline const QColor PAINEL = QColor(0x18, 0x1b, 0x1f);
inline const QColor PAINEL_ELEVADO = QColor(0x22, 0x25, 0x2b);
inline const QColor BORDA = QColor(0x2c, 0x30, 0x37);
inline const QColor TEXTO = QColor(0xd8, 0xd9, 0xe0);
inline const QColor TEXTO_FRACO = QColor(0x8e, 0x90, 0x9e);
inline const QColor AZUL = QColor(0x57, 0x94, 0xf2);
inline const QColor CIANO = QColor(0x4f, 0xc3, 0xf7);
inline const QColor VERDE = QColor(0x73, 0xbf, 0x69);
inline const QColor AMARELO = QColor(0xf2, 0xcc, 0x0c);
inline const QColor LARANJA = QColor(0xff, 0x98, 0x30);
inline const QColor VERMELHO = QColor(0xf2, 0x49, 0x5c);
inline const QColor ROXO = QColor(0xb8, 0x77, 0xd9);
inline const QColor CINZA = QColor(0x6e, 0x73, 0x80);

void aplicar(QApplication& aplicacao);

QColor corDoWorker(EstadoWorker estado);
QColor corDaImpressora(EstadoImpressora estado);
QColor corDoTrabalho(EstadoTrabalho estado);
QColor corDaSaude(SaudeGeral saude);
QColor corDaCategoria(CategoriaEvento categoria);
QColor corDaSerie(int indice);  // paleta para gráficos com várias séries

}  // namespace tema
