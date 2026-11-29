#pragma once
// =============================================================================
// Relogio — o "relógio interno" da simulação (exigido pelo checkpoint).
//
// Ideia: não existe impressora de verdade, então "imprimir uma página" é só
// esperar o tempo que a página levaria. Para a demonstração não demorar,
// o relógio é ACELERADO:
//
//     tempo simulado = tempo real decorrido / msReaisPorSegundoSimulado
//
// Exemplo com 100 ms por segundo simulado: uma impressora de 2 pág/s leva
// 0,5 s simulado por página = 50 ms reais.
//
// REGRA DO PROJETO: toda métrica (espera, retorno, tempo total) usa SOMENTE
// relogio.agora(). Nunca misturamos com o horário de parede (que só aparece
// nos logs, como informação extra).
//
// Concorrência: os dois campos são constantes depois da construção, então
// várias threads podem chamar agora() ao mesmo tempo sem mutex.
// =============================================================================
#include <chrono>
#include <thread>

class Relogio {
public:
    explicit Relogio(double msReaisPorSegundoSimulado)
        : inicio(std::chrono::steady_clock::now()),
          msPorSegundoSimulado(msReaisPorSegundoSimulado) {}

    // Segundos simulados desde que o relógio foi criado.
    double agora() const {
        std::chrono::duration<double, std::milli> decorrido =
            std::chrono::steady_clock::now() - inicio;
        return decorrido.count() / msPorSegundoSimulado;
    }

    // Converte uma DURAÇÃO simulada em duração real (para sleep/wait_for).
    std::chrono::steady_clock::duration paraDuracaoReal(double segundosSimulados) const {
        std::chrono::duration<double, std::milli> ms(segundosSimulados * msPorSegundoSimulado);
        return std::chrono::duration_cast<std::chrono::steady_clock::duration>(ms);
    }

    // Converte um INSTANTE simulado (ex.: "t = 12,5 s") no instante real
    // correspondente (para wait_until). A impressora usa isso para calcular
    // o prazo de cada página sem acumular atrasos.
    std::chrono::steady_clock::time_point instanteReal(double instanteSimulado) const {
        return inicio + paraDuracaoReal(instanteSimulado);
    }

    // Dorme por um tempo simulado. Usado só pela interface e pelos testes;
    // as threads do sistema esperam com condition_variable (interrompível).
    void dormir(double segundosSimulados) const {
        std::this_thread::sleep_for(paraDuracaoReal(segundosSimulados));
    }

    double msReaisPorSegundo() const { return msPorSegundoSimulado; }

private:
    const std::chrono::steady_clock::time_point inicio;
    const double msPorSegundoSimulado;
};
