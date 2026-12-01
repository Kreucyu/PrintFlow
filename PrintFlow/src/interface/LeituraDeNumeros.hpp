#pragma once
// =============================================================================
// LeituraDeNumeros — transforma texto digitado em número, sem "dar um jeito".
//
// Usado pelas opções da linha de comando e pelos comandos do terminal.
// std::stoi/std::stod sozinhos não bastam: "10abc" viraria 10, "1.5" viraria 1
// depois de um cast, e "nan" ou "inf" seriam aceitos. Aqui o texto INTEIRO
// precisa ser um número do tipo pedido, senão a função devolve false e 'valor'
// não muda. A faixa permitida é conferida depois (ver nucleo/Validacao.hpp).
// =============================================================================
#include <charconv>
#include <cmath>
#include <cstddef>
#include <exception>
#include <string>
#include <system_error>

inline bool lerInteiroEstrito(const std::string& texto, int& valor) {
    const char* inicio = texto.data();
    const char* fim = inicio + texto.size();
    if (texto.size() >= 2 && texto[0] == '+' && texto[1] != '-') inicio++;  // from_chars não aceita "+5"
    int lido = 0;
    const std::from_chars_result resultado = std::from_chars(inicio, fim, lido);
    if (resultado.ec != std::errc() || resultado.ptr != fim) return false;  // inválido, sobrou texto ou estourou int
    valor = lido;
    return true;
}

inline bool lerRealEstrito(const std::string& texto, double& valor) {
    // Esta lista barra o que std::stod aceitaria: "nan", "inf", hexadecimal e espaços.
    if (texto.empty() || texto.find_first_not_of("0123456789+-.eE") != std::string::npos) return false;
    try {
        std::size_t usados = 0;
        const double lido = std::stod(texto, &usados);
        if (usados != texto.size() || !std::isfinite(lido)) return false;
        valor = lido;
        return true;
    } catch (const std::exception&) {  // não é número ou estourou double
        return false;
    }
}
