#pragma once

#include "nucleo/PrintFlow.hpp"

inline int montarDemonstracao(PrintFlow& sistema) {
    int segundoWorker = sistema.adicionarWorker("worker-2");
    sistema.adicionarImpressora("Laser-A", 4.0);
    sistema.adicionarImpressora("Jato-B", 2.0);
    sistema.adicionarImpressora("Matricial-C", 1.0, segundoWorker);
    sistema.criarProcesso("Financeiro", {{"balanco.xlsx", 24}, {"notas.txt", 3, 2.0}, {"relatorio.pdf", 40, 4.0}});
    sistema.criarProcesso("RH", {{"folha.pdf", 30, 0.5}, {"contrato.docx", 8, 3.0}});
    sistema.criarProcesso("Marketing", {{"banner.png", 2, 1.0}, {"catalogo.pdf", 60, 1.0}, {"flyer.pdf", 4, 2.0}});
    return segundoWorker;
}
