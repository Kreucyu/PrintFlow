#pragma once

#include <chrono>
#include <thread>

class Relogio {
public:
    explicit Relogio(double msReaisPorSegundoSimulado)
        : inicio(std::chrono::steady_clock::now()),
          msPorSegundoSimulado(msReaisPorSegundoSimulado) {}

    double agora() const {
        const std::chrono::duration<double, std::milli> decorrido = std::chrono::steady_clock::now() - inicio;
        return decorrido.count() / msPorSegundoSimulado;
    }

    std::chrono::steady_clock::duration paraDuracaoReal(double segundosSimulados) const {
        constexpr double UM_ANO_EM_MS = 365.0 * 24.0 * 60.0 * 60.0 * 1000.0;
        double ms = segundosSimulados * msPorSegundoSimulado;
        if (!(ms > 0.0)) ms = 0.0;
        if (ms > UM_ANO_EM_MS) ms = UM_ANO_EM_MS;
        return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double, std::milli>(ms));
    }

    std::chrono::steady_clock::time_point instanteReal(double instanteSimulado) const {
        return inicio + paraDuracaoReal(instanteSimulado);
    }

    void dormir(double segundosSimulados) const {
        std::this_thread::sleep_for(paraDuracaoReal(segundosSimulados));
    }

private:
    const std::chrono::steady_clock::time_point inicio;
    const double msPorSegundoSimulado;
};
