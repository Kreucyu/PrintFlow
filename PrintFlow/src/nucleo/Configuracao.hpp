#pragma once

#include <string>

enum class PoliticaEscalonamento { FIFO, SJF_EXPERIMENTAL };

inline const char* nomeDaPolitica(PoliticaEscalonamento politica) {
    return politica == PoliticaEscalonamento::FIFO ? "FIFO" : "SJF (experimental)";
}

struct Configuracao {
    double msReaisPorSegundoSimulado = 100.0;

    int capacidadeDoSpool = 50;

    double esperaMaximaPorVaga = 5.0;

    int limiteDeFalhas = 3;

    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;

    double intervaloHeartbeat = 2.0;
    double limiteDegradado = 10.0;
    double timeoutOffline = 25.0;
    int heartbeatsParaRecuperar = 3;

    int maximoDeEventosGuardados = 500;
    bool monitoramentoAtivo = true;
    std::string arquivoDeLog;
    std::string arquivoPrometheus;
    double intervaloExportacao = 2.0;
};
