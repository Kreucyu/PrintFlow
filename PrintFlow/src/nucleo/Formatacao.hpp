// =====================================================================================================
// ARQUIVO: Formatacao.hpp
//
// O QUE É: funções pequenas para transformar números em texto no formato brasileiro (vírgula decimal).
// Usadas nas mensagens de eventos e nas telas. Não tem nada de concorrência aqui.
// =====================================================================================================
#pragma once

#include <cstdio>    // std::snprintf (formatação ao estilo C, ≈ String.format)
#include <string>

// decimal(3.14159, 2) -> "3,14". "casas = 1" é um parâmetro com valor padrão (como no C#).
inline std::string decimal(double valor, int casas = 1) {
    // [C++] "char texto[64]" é um vetor de 64 caracteres na pilha (um buffer de texto ao estilo C).
    char texto[64];
    // Escreve o número com "casas" casas decimais (≈ String.format("%.2f", valor)).
    std::snprintf(texto, sizeof(texto), "%.*f", casas, valor);
    std::string resultado = texto;
    // Troca o ponto pela vírgula. [C++] "for (char& c : resultado)" ≈ "for (char c : texto)" do Java,
    // mas o "&" faz "c" ser uma REFERÊNCIA ao caractere: alterar "c" altera o texto de verdade.
    for (char& c : resultado) {
        if (c == '.') c = ',';
    }
    return resultado;
}

// segundos(2.5) -> "2,5 s"
inline std::string segundos(double valor) { return decimal(valor, 1) + " s"; }

// nomeDoTrabalho(7) -> "J7" (é assim que os trabalhos aparecem nos eventos e telas).
inline std::string nomeDoTrabalho(int id) { return "J" + std::to_string(id); }
