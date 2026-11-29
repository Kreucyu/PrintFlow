#pragma once
// =============================================================================
// Formatacao — pequenas funções para escrever números e identificadores nas
// mensagens de log e no painel. Não tem nenhuma lógica do sistema.
// =============================================================================
#include <cstdio>
#include <string>

// Formata com 'casas' casas decimais e vírgula (padrão brasileiro): 25,0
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
