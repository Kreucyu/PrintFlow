#pragma once

#include <sstream>
#include <string>

template <typename Numero>
bool lerNumero(const std::string& texto, Numero& valor) {
    std::istringstream entrada(texto);
    Numero lido{};
    if (!(entrada >> std::noskipws >> lido) || !entrada.eof()) return false;
    valor = lido;
    return true;
}
