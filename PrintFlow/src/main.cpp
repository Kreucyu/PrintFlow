// =============================================================================
// main.cpp — ponto de entrada do PrintFlow.
//
//   printflow                     modo interativo (terminal)
//   printflow --testes            executa todos os cenários (código de saída = nº de falhas)
//   printflow --cenario 7         executa um cenário
//   printflow --ajuda             lista todas as opções
// =============================================================================
#include <iostream>
#include <string>

#include "interface/InterfaceTerminal.hpp"
#include "interface/Painel.hpp"
#include "nucleo/Configuracao.hpp"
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

Configuração (todas as durações em segundos SIMULADOS):
  --ms-por-segundo <ms>      ms reais por segundo simulado (padrão 100)
  --capacidade <n>           capacidade do spool (padrão 50)
  --espera-vaga <s>          espera máxima por vaga; 0 = rejeita na hora (padrão 5)
  --limite-falhas <n>        falhas até a DLQ; 0 = sem limite (padrão 3)
  --heartbeat <s>            intervalo do heartbeat (padrão 2)
  --degradado <s>            atraso para DEGRADED (padrão 10)
  --timeout <s>              atraso para OFFLINE (padrão 25)
  --sjf                      política SJF experimental (padrão: FIFO)
  --log <arquivo>            grava todos os eventos em arquivo
  --prometheus <arquivo>     exporta métricas periodicamente (formato Prometheus)
  --sem-monitoramento        começa com o monitoramento desligado
  --sem-cores                desliga as cores ANSI
)";
}

// Lê um número da linha de comando; avisa e devolve false se for inválido.
bool lerNumero(int argc, char* argv[], int& i, double& destino) {
    if (i + 1 >= argc) {
        std::cerr << "faltou o valor de " << argv[i] << '\n';
        return false;
    }
    try {
        destino = std::stod(argv[++i]);
        return true;
    } catch (const std::exception&) {
        std::cerr << "valor inválido para " << argv[i - 1] << ": " << argv[i] << '\n';
        return false;
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    prepararPlataforma();

    Configuracao config;
    bool rodarTestes = false;
    int cenario = 0;

    for (int i = 1; i < argc; i++) {
        std::string opcao = argv[i];
        double valor = 0.0;
        bool ok = true;
        if (opcao == "--ajuda" || opcao == "-h" || opcao == "--help") {
            mostrarOpcoes();
            restaurarPlataforma();
            return 0;
        } else if (opcao == "--testes") {
            rodarTestes = true;
        } else if (opcao == "--cenario") {
            ok = lerNumero(argc, argv, i, valor);
            cenario = static_cast<int>(valor);
        } else if (opcao == "--ms-por-segundo") {
            ok = lerNumero(argc, argv, i, valor) && valor > 0;
            config.msReaisPorSegundoSimulado = valor;
        } else if (opcao == "--capacidade") {
            ok = lerNumero(argc, argv, i, valor) && valor >= 1;
            config.capacidadeDoSpool = static_cast<int>(valor);
        } else if (opcao == "--espera-vaga") {
            ok = lerNumero(argc, argv, i, valor) && valor >= 0;
            config.esperaMaximaPorVaga = valor;
        } else if (opcao == "--limite-falhas") {
            ok = lerNumero(argc, argv, i, valor);
            config.limiteDeFalhas = static_cast<int>(valor);
        } else if (opcao == "--heartbeat") {
            ok = lerNumero(argc, argv, i, valor) && valor > 0;
            config.intervaloHeartbeat = valor;
        } else if (opcao == "--degradado") {
            ok = lerNumero(argc, argv, i, valor) && valor > 0;
            config.limiteDegradado = valor;
        } else if (opcao == "--timeout") {
            ok = lerNumero(argc, argv, i, valor) && valor > 0;
            config.timeoutOffline = valor;
        } else if (opcao == "--sjf") {
            config.politica = PoliticaEscalonamento::SJF_EXPERIMENTAL;
        } else if (opcao == "--log" && i + 1 < argc) {
            config.arquivoDeLog = argv[++i];
        } else if (opcao == "--prometheus" && i + 1 < argc) {
            config.arquivoPrometheus = argv[++i];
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
        InterfaceTerminal terminal(config);
        terminal.executar();
    }

    restaurarPlataforma();
    return codigoDeSaida;
}
