// =====================================================================================================
// ARQUIVO: Autoteste.hpp
//
// O QUE É: o teste automático da GUI (printflow_gui.exe --autoteste). Abre a ponte e a janela "fora da
// tela", clica nos botões por código e confere os resultados. Detalhes em Autoteste.cpp.
// Devolve o número de verificações que falharam (0 = tudo certo), que vira o código de saída do programa.
// =====================================================================================================
#pragma once

#include <QString>

int executarAutoteste(const QString& pastaDeCapturas, const QString& arquivoDeRelatorio);
