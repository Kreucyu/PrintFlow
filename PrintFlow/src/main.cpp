// =============================================================================
// main.cpp — ponto de entrada do PrintFlow.
//
//   printflow                     modo interativo (terminal)
//   printflow --testes            executa todos os cenários (código de saída = nº de falhas)
//   printflow --cenario 7         executa um cenário
//   printflow --ajuda             lista todas as opções
//
// Códigos de saída: 0 = ok · 2 = opção ou valor inválido · 3 = não foi possível
// iniciar (ex.: log ou arquivo do Prometheus inacessível). Com --testes, é o
// número de cenários que falharam; com --cenario, 1 = o cenário falhou.
// =============================================================================
#include <exception>
#include <iostream>
#include <limits>
#include <string>

#include "interface/InterfaceTerminal.hpp"
#include "interface/LeituraDeNumeros.hpp"
#include "interface/Painel.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Validacao.hpp"
#include "testes/Cenarios.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#endif

namespace {

// Ajustes que só existem no Windows. Nada disso afeta a lógica do sistema.
void prepararPlataforma() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // acentos e desenhos (─ █ ●) aparecem corretamente
    SetConsoleCP(CP_UTF8);
    HANDLE saida = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD modo = 0;
    if (GetConsoleMode(saida, &modo)) {
        SetConsoleMode(saida, modo | ENABLE_VIRTUAL_TERMINAL_PROCESSING);  // cores ANSI
    }
    // Por padrão o Windows acorda threads com resolução de ~15,6 ms. Pedimos 1 ms
    // para que o relógio acelerado da simulação fique mais preciso.
    timeBeginPeriod(1);
#endif
}

void restaurarPlataforma() {
#ifdef _WIN32
    timeEndPeriod(1);
#endif
}

void mostrarOpcoes() {
    std::cout << R"(
PrintFlow - Simulador de Spooling de Impressão

Uso: printflow [opções]

Modos:
  (sem opções)               modo interativo
  --testes                   executa todos os cenários e sai (código de saída = nº de falhas)
  --cenario <n>              executa um cenário e sai
  --ajuda                    mostra esta ajuda

Configuração (todas as durações em segundos SIMULADOS; <n> = só inteiros):
  --ms-por-segundo <ms>      ms reais por segundo simulado, 0.001 a 60000 (padrão 100)
  --capacidade <n>           capacidade do spool, 1 a 100000 (padrão 50)
  --espera-vaga <s>          espera máxima por vaga, até 1000000; 0 = rejeita na hora (padrão 5)
  --limite-falhas <n>        falhas até a DLQ; 0 = sem limite (padrão 3)
  --heartbeat <s>            intervalo do heartbeat, 0.001 a 1000000 (padrão 2)
  --degradado <s>            atraso para DEGRADED, 0.001 a 1000000 (padrão 10)
  --timeout <s>              atraso para OFFLINE, 0.001 a 1000000 (padrão 25)
  --sjf                      política SJF experimental (padrão: FIFO)
  --log <arquivo>            grava todos os eventos em arquivo
  --prometheus <arquivo>     exporta métricas periodicamente (formato Prometheus)
  --sem-monitoramento        começa com o monitoramento desligado
  --sem-cores                desliga as cores ANSI

Códigos de saída: 0 = ok, 2 = opção ou valor inválido, 3 = não foi possível iniciar
)";
}

// Lê o valor de uma opção; avisa e devolve false se estiver faltando.
bool lerTexto(int argc, char* argv[], int& i, std::string& destino) {
    if (i + 1 >= argc) {
        std::cerr << "faltou o valor de " << argv[i] << '\n';
        return false;
    }
    destino = argv[++i];
    return true;
}

// As duas funções abaixo avisam e devolvem false se o valor não for um número
// do tipo pedido ou estiver fora da faixa. 'destino' só muda se estiver tudo certo.
bool lerReal(int argc, char* argv[], int& i, double minimo, double maximo, double& destino) {
    const std::string opcao = argv[i];
    std::string texto;
    if (!lerTexto(argc, argv, i, texto)) return false;
    double lido = 0.0;
    if (!lerRealEstrito(texto, lido)) {
        std::cerr << "valor inválido para " << opcao << ": '" << texto << "'; use um número de "
                  << textoDoNumero(minimo) << " a " << textoDoNumero(maximo) << '\n';
        return false;
    }
    const std::string erro = validarReal(opcao, lido, minimo, maximo);
    if (!erro.empty()) {
        std::cerr << "valor inválido para " << erro << '\n';
        return false;
    }
    destino = lido;
    return true;
}

bool lerInteiro(int argc, char* argv[], int& i, int minimo, int maximo, int& destino) {
    const std::string opcao = argv[i];
    std::string texto;
    if (!lerTexto(argc, argv, i, texto)) return false;
    int lido = 0;
    if (!lerInteiroEstrito(texto, lido)) {
        std::cerr << "valor inválido para " << opcao << ": '" << texto << "'; use um inteiro de " << minimo
                  << " a " << maximo << '\n';
        return false;
    }
    const std::string erro = validarInteiro(opcao, lido, minimo, maximo);
    if (!erro.empty()) {
        std::cerr << "valor inválido para " << erro << '\n';
        return false;
    }
    destino = lido;
    return true;
}

}  // namespace

int main(int argc, char* argv[]) {
    prepararPlataforma();

    Configuracao config;
    bool rodarTestes = false;
    int cenario = 0;

    const int MAIOR_INTEIRO = std::numeric_limits<int>::max();
    for (int i = 1; i < argc; i++) {
        std::string opcao = argv[i];
        bool ok = true;
        if (opcao == "--ajuda" || opcao == "-h" || opcao == "--help") {
            mostrarOpcoes();
            restaurarPlataforma();
            return 0;
        } else if (opcao == "--testes") {
            rodarTestes = true;
        } else if (opcao == "--cenario") {
            ok = lerInteiro(argc, argv, i, 1, MAIOR_INTEIRO, cenario);
        } else if (opcao == "--ms-por-segundo") {
            ok = lerReal(argc, argv, i, limites::RELOGIO_MINIMO, limites::RELOGIO_MAXIMO,
                         config.msReaisPorSegundoSimulado);
        } else if (opcao == "--capacidade") {
            ok = lerInteiro(argc, argv, i, 1, limites::CAPACIDADE_MAXIMA, config.capacidadeDoSpool);
        } else if (opcao == "--espera-vaga") {
            ok = lerReal(argc, argv, i, 0.0, limites::DURACAO_MAXIMA, config.esperaMaximaPorVaga);
        } else if (opcao == "--limite-falhas") {
            // 0 ou negativo = sem limite (contrato de Configuracao.hpp).
            ok = lerInteiro(argc, argv, i, std::numeric_limits<int>::min(), MAIOR_INTEIRO, config.limiteDeFalhas);
        } else if (opcao == "--heartbeat") {
            ok = lerReal(argc, argv, i, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA, config.intervaloHeartbeat);
        } else if (opcao == "--degradado") {
            ok = lerReal(argc, argv, i, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA, config.limiteDegradado);
        } else if (opcao == "--timeout") {
            ok = lerReal(argc, argv, i, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA, config.timeoutOffline);
        } else if (opcao == "--sjf") {
            config.politica = PoliticaEscalonamento::SJF_EXPERIMENTAL;
        } else if (opcao == "--log") {
            ok = lerTexto(argc, argv, i, config.arquivoDeLog);
        } else if (opcao == "--prometheus") {
            ok = lerTexto(argc, argv, i, config.arquivoPrometheus);
        } else if (opcao == "--sem-monitoramento") {
            config.monitoramentoAtivo = false;
        } else if (opcao == "--sem-cores") {
            painel::ativarCores(false);
        } else {
            std::cerr << "opção desconhecida: " << opcao << " (use --ajuda)\n";
            ok = false;
        }
        if (!ok) {
            restaurarPlataforma();
            return 2;
        }
    }

    int codigoDeSaida = 0;
    if (rodarTestes) {
        codigoDeSaida = cenarios::executarTodos();
    } else if (cenario != 0) {
        codigoDeSaida = cenarios::executar(cenario) ? 0 : 1;
    } else {
        try {
            InterfaceTerminal terminal(config);
            if (!terminal.executar()) codigoDeSaida = 3;
        } catch (const std::exception& e) {  // ex.: o SO não conseguiu criar uma thread
            std::cerr << "erro ao executar o PrintFlow: " << e.what() << '\n';
            codigoDeSaida = 3;
        }
    }

    restaurarPlataforma();
    return codigoDeSaida;
}
