// =====================================================================================================
// ARQUIVO: LeituraDeNumeros.hpp
//
// O QUE É: converte texto em número de forma RIGOROSA: "12" vira 12, mas "12abc", " 12", "1.5" (para
// inteiro) e "" são recusados. Usado pela CLI (main.cpp e InterfaceTerminal) e pela GUI.
// =====================================================================================================
#pragma once

#include <sstream>
#include <string>

// [C++] Função genérica (template): funciona para int, double etc. ≈ <T> boolean lerNumero(String, ref T).
//       "Numero& valor" é um parâmetro de SAÍDA (≈ "out" do C#): só é alterado se a leitura der certo.
template <typename Numero>
bool lerNumero(const std::string& texto, Numero& valor) {
    std::istringstream entrada(texto);
    Numero lido{};
    // std::noskipws = NÃO pula espaços (então " 12" falha). "!entrada.eof()" = sobrou texto depois do número.
    if (!(entrada >> std::noskipws >> lido) || !entrada.eof()) return false;
    valor = lido;
    return true;
}
