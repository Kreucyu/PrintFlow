#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "interface/InterfaceTerminal.hpp"
#include "interface/LeituraDeNumeros.hpp"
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
void prepararPlataforma() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    HANDLE saida = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD modo = 0;
    if (GetConsoleMode(saida, &modo)) {
        SetConsoleMode(saida, modo | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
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

struct Opcoes {
    Configuracao config;
    bool mostrarAjuda = false;
    bool rodarTestes = false;
    std::optional<int> cenario;
};

template <typename Numero>
Numero converter(const std::string& opcao, const std::string& texto) {
    Numero valor{};
    if (!lerNumero(texto, valor)) throw std::invalid_argument("valor inválido para " + opcao + ": '" + texto + "'");
    return valor;
}

Opcoes lerOpcoes(const std::vector<std::string>& argumentos) {
    Opcoes opcoes;
    Configuracao& config = opcoes.config;

    for (size_t i = 0; i < argumentos.size(); i++) {
        const std::string& opcao = argumentos[i];
        const auto texto = [&] {
            if (i + 1 == argumentos.size()) throw std::invalid_argument("faltou o valor de " + opcao);
            return argumentos[++i];
        };
        const auto inteiro = [&] { return converter<int>(opcao, texto()); };
        const auto real = [&] { return converter<double>(opcao, texto()); };

        if (opcao == "--ajuda" || opcao == "-h" || opcao == "--help") opcoes.mostrarAjuda = true;
        else if (opcao == "--testes") opcoes.rodarTestes = true;
        else if (opcao == "--cenario") opcoes.cenario = inteiro();
        else if (opcao == "--ms-por-segundo") config.msReaisPorSegundoSimulado = real();
        else if (opcao == "--capacidade") config.capacidadeDoSpool = inteiro();
        else if (opcao == "--espera-vaga") config.esperaMaximaPorVaga = real();
        else if (opcao == "--limite-falhas") config.limiteDeFalhas = inteiro();
        else if (opcao == "--heartbeat") config.intervaloHeartbeat = real();
        else if (opcao == "--degradado") config.limiteDegradado = real();
        else if (opcao == "--timeout") config.timeoutOffline = real();
        else if (opcao == "--sjf") config.politica = PoliticaEscalonamento::SJF_EXPERIMENTAL;
        else if (opcao == "--log") config.arquivoDeLog = texto();
        else if (opcao == "--prometheus") config.arquivoPrometheus = texto();
        else if (opcao == "--sem-monitoramento") config.monitoramentoAtivo = false;
        else if (opcao == "--sem-cores") painel::ativarCores(false);
        else throw std::invalid_argument("opção desconhecida: " + opcao + " (use --ajuda)");
    }
    return opcoes;
}

int executar(const Opcoes& opcoes) {
    if (opcoes.mostrarAjuda) {
        mostrarOpcoes();
        return 0;
    }
    if (opcoes.rodarTestes) return cenarios::executarTodos();
    if (opcoes.cenario) return cenarios::executar(*opcoes.cenario) ? 0 : 1;

    InterfaceTerminal terminal(opcoes.config);
    terminal.executar();
    return 0;
}
}

int main(int argc, char* argv[]) {
    prepararPlataforma();
    int codigoDeSaida = 0;
    try {
        codigoDeSaida = executar(lerOpcoes({argv + 1, argv + argc}));
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << '\n';
        codigoDeSaida = 2;
    } catch (const std::exception& e) {
        std::cerr << "erro ao executar o PrintFlow: " << e.what() << '\n';
        codigoDeSaida = 3;
    }
    restaurarPlataforma();
    return codigoDeSaida;
}
