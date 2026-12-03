#pragma once

#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "modelos/Processo.hpp"
#include "nucleo/Configuracao.hpp"

namespace limites {
inline constexpr double RELOGIO_MINIMO = 0.001;
inline constexpr double RELOGIO_MAXIMO = 60000.0;
inline constexpr double DURACAO_MINIMA = 0.001;
inline constexpr double DURACAO_MAXIMA = 1000000.0;
inline constexpr double EXPORTACAO_MINIMA = 0.001;
inline constexpr double EXPORTACAO_MAXIMA = 86400.0;
inline constexpr int CAPACIDADE_MAXIMA = 100000;
inline constexpr int HEARTBEATS_MAXIMO = 1000;
inline constexpr int EVENTOS_GUARDADOS_MAXIMO = 1000000;

inline constexpr double VELOCIDADE_MINIMA = 0.001;
inline constexpr double VELOCIDADE_MAXIMA = 10000.0;
inline constexpr int PAGINAS_POR_TRABALHO = 100000;
inline constexpr std::size_t PEDIDOS_POR_PROCESSO = 10000;
inline constexpr std::size_t TAMANHO_DO_TEXTO = 255;

inline constexpr int CARGA_PROCESSOS = 200;
inline constexpr int CARGA_TRABALHOS = 200;
inline constexpr int CARGA_PAGINAS = 500;
inline constexpr double MONITOR_MAXIMO = 3600.0;
}

inline std::string textoDoNumero(double valor) {
    std::ostringstream saida;
    saida.precision(10);
    saida << valor;
    return saida.str();
}

inline std::string validarReal(const std::string& campo, double valor, double minimo, double maximo) {
    if (std::isfinite(valor) && valor >= minimo && valor <= maximo) return "";
    return campo + ": recebido " + textoDoNumero(valor) + "; use um número de " + textoDoNumero(minimo) +
           " a " + textoDoNumero(maximo);
}

inline std::string validarInteiro(const std::string& campo, int valor, int minimo, int maximo) {
    if (valor >= minimo && valor <= maximo) return "";
    return campo + ": recebido " + std::to_string(valor) + "; use um inteiro de " + std::to_string(minimo) +
           " a " + std::to_string(maximo);
}

inline std::string validarTexto(const std::string& campo, const std::string& texto) {
    if (texto.size() > limites::TAMANHO_DO_TEXTO) {
        return campo + ": recebidos " + std::to_string(texto.size()) + " bytes; o máximo é " +
               std::to_string(limites::TAMANHO_DO_TEXTO);
    }
    for (unsigned char c : texto) {
        if (c < 32 || c == 127) return campo + ": use só caracteres visíveis";
    }
    return "";
}

inline std::string primeiroErro(const std::vector<std::string>& erros) {
    for (const std::string& erro : erros) {
        if (!erro.empty()) return erro;
    }
    return "";
}

inline std::string validarVelocidade(double paginasPorSegundo) {
    return validarReal("velocidade", paginasPorSegundo, limites::VELOCIDADE_MINIMA, limites::VELOCIDADE_MAXIMA);
}

inline std::string validarPedido(const PedidoDeImpressao& pedido) {
    return primeiroErro({
        validarTexto("nome do arquivo", pedido.arquivo),
        validarInteiro("páginas", pedido.paginas, 1, limites::PAGINAS_POR_TRABALHO),
        validarReal("intervalo antes do envio", pedido.intervaloAntes, 0.0, limites::DURACAO_MAXIMA),
    });
}

inline std::string validarProcesso(const std::string& nome, const std::vector<PedidoDeImpressao>& pedidos) {
    if (pedidos.size() > limites::PEDIDOS_POR_PROCESSO) {
        return "pedidos do processo: recebidos " + std::to_string(pedidos.size()) + "; o máximo é " +
               std::to_string(limites::PEDIDOS_POR_PROCESSO);
    }
    std::vector<std::string> erros{validarTexto("nome do processo", nome)};
    for (const PedidoDeImpressao& pedido : pedidos) erros.push_back(validarPedido(pedido));
    return primeiroErro(erros);
}

inline std::string validarCarga(int processos, int trabalhos, int maximoDePaginas) {
    return primeiroErro({
        validarInteiro("processos", processos, 1, limites::CARGA_PROCESSOS),
        validarInteiro("trabalhos por processo", trabalhos, 1, limites::CARGA_TRABALHOS),
        validarInteiro("máximo de páginas", maximoDePaginas, 1, limites::CARGA_PAGINAS),
    });
}

inline std::string validarConfiguracao(const Configuracao& c) {
    using namespace limites;
    return primeiroErro({
        validarReal("msReaisPorSegundoSimulado", c.msReaisPorSegundoSimulado, RELOGIO_MINIMO, RELOGIO_MAXIMO),
        validarInteiro("capacidadeDoSpool", c.capacidadeDoSpool, 1, CAPACIDADE_MAXIMA),
        validarReal("esperaMaximaPorVaga", c.esperaMaximaPorVaga, 0.0, DURACAO_MAXIMA),
        validarReal("intervaloHeartbeat", c.intervaloHeartbeat, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarReal("limiteDegradado", c.limiteDegradado, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarReal("timeoutOffline", c.timeoutOffline, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarInteiro("heartbeatsParaRecuperar", c.heartbeatsParaRecuperar, 1, HEARTBEATS_MAXIMO),
        validarInteiro("maximoDeEventosGuardados", c.maximoDeEventosGuardados, 1, EVENTOS_GUARDADOS_MAXIMO),
        validarReal("intervaloExportacao", c.intervaloExportacao, EXPORTACAO_MINIMA, EXPORTACAO_MAXIMA),
    });
}
