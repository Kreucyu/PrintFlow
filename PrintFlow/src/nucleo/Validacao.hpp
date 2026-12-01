#pragma once
// =============================================================================
// Validacao — as regras e os limites das entradas, em um único lugar.
//
// O núcleo, a CLI e a GUI usam ESTAS funções e constantes. Assim um valor
// recusado em uma interface também é recusado nas outras.
//
// Cada função devolve "" se o valor é válido, ou uma mensagem com o campo, o
// valor recebido e a regra. São funções puras: não guardam estado.
//
// Por que existem limites máximos?
//   - durações: RELOGIO_MAXIMO x DURACAO_MAXIMA dá ~1,9 ano real, bem abaixo do
//     que o steady_clock consegue representar (~292 anos);
//   - capacidade e carga: são os tetos que a GUI já usava. Cada processo da
//     carga é uma thread, e cada trabalho ocupa memória;
//   - textos: vão para o log (uma linha por evento); uma quebra de linha no
//     nome de um arquivo criaria uma linha falsa no log.
//
// 'limiteDeFalhas' não aparece aqui de propósito: 0 ou negativo significa
// "sem limite" (ver Configuracao.hpp), então qualquer inteiro é válido.
// =============================================================================
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "modelos/Processo.hpp"
#include "nucleo/Configuracao.hpp"

namespace limites {
// ----- Configuração -----------------------------------------------------------
inline constexpr double RELOGIO_MINIMO = 0.001;      // ms reais por segundo simulado
inline constexpr double RELOGIO_MAXIMO = 60000.0;
inline constexpr double DURACAO_MINIMA = 0.001;      // segundos simulados (quando precisa ser > 0)
inline constexpr double DURACAO_MAXIMA = 1000000.0;
inline constexpr double EXPORTACAO_MINIMA = 0.001;   // segundos REAIS entre exportações
inline constexpr double EXPORTACAO_MAXIMA = 86400.0;
inline constexpr int CAPACIDADE_MAXIMA = 100000;
inline constexpr int HEARTBEATS_MAXIMO = 1000;
inline constexpr int EVENTOS_GUARDADOS_MAXIMO = 1000000;
// ----- Impressoras, processos e trabalhos --------------------------------------
inline constexpr double VELOCIDADE_MINIMA = 0.001;   // páginas por segundo simulado
inline constexpr double VELOCIDADE_MAXIMA = 10000.0;
inline constexpr int PAGINAS_POR_TRABALHO = 100000;
inline constexpr std::size_t PEDIDOS_POR_PROCESSO = 10000;
inline constexpr std::size_t TAMANHO_DO_TEXTO = 255;  // bytes (nomes de arquivo, processo...)
// ----- Comandos "carga" (CLI e GUI) e "monitor" (CLI) ---------------------------
inline constexpr int CARGA_PROCESSOS = 200;
inline constexpr int CARGA_TRABALHOS = 200;          // por processo
inline constexpr int CARGA_PAGINAS = 500;            // por trabalho
inline constexpr double MONITOR_MAXIMO = 3600.0;     // segundos reais
}  // namespace limites

inline std::string textoDoNumero(double valor) {
    std::ostringstream saida;
    saida.precision(10);
    saida << valor;
    return saida.str();
}

// NaN e infinito nunca são válidos (as comparações abaixo os recusam).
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

// Vazio é permitido (vira um nome automático).
inline std::string validarTexto(const std::string& campo, const std::string& texto) {
    if (texto.size() > limites::TAMANHO_DO_TEXTO) {
        return campo + ": recebidos " + std::to_string(texto.size()) + " bytes; o máximo é " +
               std::to_string(limites::TAMANHO_DO_TEXTO);
    }
    for (unsigned char c : texto) {
        if (c < 32 || c == 127) {
            return campo + ": recebido o caractere de controle de código " + std::to_string(static_cast<int>(c)) +
                   "; use só caracteres visíveis";
        }
    }
    return "";
}

inline std::string validarVelocidade(double paginasPorSegundo) {
    return validarReal("velocidade", paginasPorSegundo, limites::VELOCIDADE_MINIMA, limites::VELOCIDADE_MAXIMA);
}

inline std::string validarPedido(const PedidoDeImpressao& pedido) {
    std::string erro = validarTexto("nome do arquivo", pedido.arquivo);
    if (erro.empty()) erro = validarInteiro("páginas", pedido.paginas, 1, limites::PAGINAS_POR_TRABALHO);
    if (erro.empty()) erro = validarReal("intervalo antes do envio", pedido.intervaloAntes, 0.0, limites::DURACAO_MAXIMA);
    return erro;
}

inline std::string validarProcesso(const std::string& nome, const std::vector<PedidoDeImpressao>& pedidos) {
    std::string erro = validarTexto("nome do processo", nome);
    if (erro.empty() && pedidos.size() > limites::PEDIDOS_POR_PROCESSO) {
        erro = "pedidos do processo: recebidos " + std::to_string(pedidos.size()) + "; o máximo é " +
               std::to_string(limites::PEDIDOS_POR_PROCESSO);
    }
    for (std::size_t i = 0; erro.empty() && i < pedidos.size(); i++) {
        erro = validarPedido(pedidos[i]);
        if (!erro.empty()) erro = "pedido " + std::to_string(i + 1) + ", " + erro;
    }
    return erro;
}

inline std::string validarCarga(int processos, int trabalhos, int maximoDePaginas) {
    std::string erro = validarInteiro("processos", processos, 1, limites::CARGA_PROCESSOS);
    if (erro.empty()) erro = validarInteiro("trabalhos por processo", trabalhos, 1, limites::CARGA_TRABALHOS);
    if (erro.empty()) erro = validarInteiro("máximo de páginas", maximoDePaginas, 1, limites::CARGA_PAGINAS);
    return erro;
}

inline std::string validarConfiguracao(const Configuracao& c) {
    using namespace limites;
    const std::string erros[] = {
        validarReal("msReaisPorSegundoSimulado", c.msReaisPorSegundoSimulado, RELOGIO_MINIMO, RELOGIO_MAXIMO),
        validarInteiro("capacidadeDoSpool", c.capacidadeDoSpool, 1, CAPACIDADE_MAXIMA),
        validarReal("esperaMaximaPorVaga", c.esperaMaximaPorVaga, 0.0, DURACAO_MAXIMA),
        validarReal("intervaloHeartbeat", c.intervaloHeartbeat, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarReal("limiteDegradado", c.limiteDegradado, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarReal("timeoutOffline", c.timeoutOffline, DURACAO_MINIMA, DURACAO_MAXIMA),
        validarInteiro("heartbeatsParaRecuperar", c.heartbeatsParaRecuperar, 1, HEARTBEATS_MAXIMO),
        validarInteiro("maximoDeEventosGuardados", c.maximoDeEventosGuardados, 1, EVENTOS_GUARDADOS_MAXIMO),
        validarReal("intervaloExportacao", c.intervaloExportacao, EXPORTACAO_MINIMA, EXPORTACAO_MAXIMA),
    };
    for (const std::string& erro : erros) {
        if (!erro.empty()) return erro;
    }
    return "";
}
