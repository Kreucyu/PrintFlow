#pragma once

#include <cstdio>
#include <string>

inline std::string decimal(double valor, int casas = 1) {
    char texto[64];
    std::snprintf(texto, sizeof(texto), "%.*f", casas, valor);
    std::string resultado = texto;
    for (char& c : resultado) {
        if (c == '.') c = ',';
    }
    return resultado;
}

inline std::string segundos(double valor) { return decimal(valor, 1) + " s"; }

inline std::string nomeDoTrabalho(int id) { return "J" + std::to_string(id); }
