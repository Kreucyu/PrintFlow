#pragma once
// =============================================================================
// Demonstracao — monta o cenário "demo" usado na apresentação.
//
// Usado pela CLI (comando "demo") e pela GUI (botão "Demo"), para que as duas
// interfaces montem exatamente o mesmo cenário. Só chama a API pública do
// PrintFlow; não tem nenhuma lógica própria.
// =============================================================================
#include "nucleo/PrintFlow.hpp"

// Cria worker-2, três impressoras (4, 2 e 1 pág/s) e três processos.
// Devolve o id do worker-2 (0 se o sistema não aceitou).
inline int montarDemonstracao(PrintFlow& sistema) {
    int segundoWorker = sistema.adicionarWorker("worker-2");
    sistema.adicionarImpressora("Laser-A", 4.0);  // primeiro worker
    sistema.adicionarImpressora("Jato-B", 2.0);
    sistema.adicionarImpressora("Matricial-C", 1.0, segundoWorker);
    sistema.criarProcesso("Financeiro", {{"balanco.xlsx", 24}, {"notas.txt", 3, 2.0}, {"relatorio.pdf", 40, 4.0}});
    sistema.criarProcesso("RH", {{"folha.pdf", 30, 0.5}, {"contrato.docx", 8, 3.0}});
    sistema.criarProcesso("Marketing", {{"banner.png", 2, 1.0}, {"catalogo.pdf", 60, 1.0}, {"flyer.pdf", 4, 2.0}});
    return segundoWorker;
}
