// =====================================================================================================
// ARQUIVO: Relogio.hpp
//
// O QUE É:
//   O relógio SIMULADO. A simulação conta o tempo em "segundos simulados" (ex.: uma impressora de 2 pág/s
//   leva 0,5 s simulado por página). Para a demonstração não demorar, 1 segundo simulado passa em poucos
//   milissegundos reais (configurável). Esta classe converte entre os dois tempos.
//
// CONCEITOS DE SO:
//   [SO: TIMER] faz o papel do timer de hardware: dá a noção de tempo para os prazos (cada página impressa,
//   heartbeat, espera por vaga). Todas as esperas do sistema usam este relógio.
//
// [C++] Esta classe é toda escrita no .hpp (não tem .cpp) porque os métodos são curtos.
// =====================================================================================================
#pragma once

#include <chrono>   // tempo do C++: steady_clock (relógio que nunca anda para trás), durações etc.
#include <thread>   // std::this_thread::sleep_for (≈ Thread.sleep / Thread.Sleep)

class Relogio {
public:
    // [C++] "explicit" impede conversões automáticas (evita que um double vire um Relogio sem querer).
    // O relógio começa a contar no instante em que é criado (inicio = agora).
    explicit Relogio(double msReaisPorSegundoSimulado)
        : inicio(std::chrono::steady_clock::now()),
          msPorSegundoSimulado(msReaisPorSegundoSimulado) {}

    // Quantos segundos SIMULADOS se passaram desde a criação do relógio.
    // Ex.: com 100 ms por segundo simulado, depois de 1.000 ms reais, agora() devolve 10,0.
    double agora() const {
        const std::chrono::duration<double, std::milli> decorrido = std::chrono::steady_clock::now() - inicio;
        return decorrido.count() / msPorSegundoSimulado;
    }

    // Converte uma duração simulada em duração REAL (o tipo que as funções de espera do C++ usam).
    std::chrono::steady_clock::duration paraDuracaoReal(double segundosSimulados) const {
        constexpr double UM_ANO_EM_MS = 365.0 * 24.0 * 60.0 * 60.0 * 1000.0;
        double ms = segundosSimulados * msPorSegundoSimulado;
        // Proteções: valores negativos ou "NaN" viram 0; valores absurdos são limitados a 1 ano
        // (evita estouro numérico na conversão). "!(ms > 0.0)" também é verdadeiro para NaN.
        if (!(ms > 0.0)) ms = 0.0;
        if (ms > UM_ANO_EM_MS) ms = UM_ANO_EM_MS;
        return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double, std::milli>(ms));
    }

    // Converte um INSTANTE simulado (ex.: "t = 12,5 s") no instante real correspondente.
    // A impressora usa isto como prazo de cada página em cv.wait_until(...).
    std::chrono::steady_clock::time_point instanteReal(double instanteSimulado) const {
        return inicio + paraDuracaoReal(instanteSimulado);
    }

    // Dorme a thread atual por um tempo simulado. ≈ Thread.sleep(ms) do Java / Thread.Sleep(ms) do C#.
    void dormir(double segundosSimulados) const {
        std::this_thread::sleep_for(paraDuracaoReal(segundosSimulados));
    }

private:
    // Os dois campos são "const": definidos no construtor e nunca mais mudam. Por isso o relógio pode ser
    // lido por qualquer thread ao mesmo tempo SEM mutex (ninguém escreve nele).
    const std::chrono::steady_clock::time_point inicio;
    const double msPorSegundoSimulado;
};
