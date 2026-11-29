#pragma once
// =============================================================================
// Autoteste — testes automáticos da GUI, sem precisar de alguém clicando.
//
//   printflow_gui --autoteste [--capturas <pasta>] [--relatorio <arquivo>]
//
// Roda com a plataforma "offscreen" do Qt (janela invisível). Usa a PonteNucleo
// exatamente como os botões usam e confere o resultado nos pacotes que chegam
// à thread da GUI. Com --capturas, salva um PNG de cada página.
//
// Devolve 0 se tudo passou; caso contrário, o número de verificações que falharam.
// =============================================================================
#include <QString>

int executarAutoteste(const QString& pastaDeCapturas, const QString& arquivoDeRelatorio);
