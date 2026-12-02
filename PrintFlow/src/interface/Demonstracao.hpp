// =====================================================================================================
// ARQUIVO: Demonstracao.hpp
//
// O QUE É: monta o cenário de demonstração (o comando "demo" da CLI e o botão "Demo" da GUI usam esta
// mesma função): 2 workers, 3 impressoras de velocidades diferentes e 3 processos com vários pedidos.
// Com isso dá para ver na hora: fila FIFO, despacho para a impressora mais rápida, threads produtoras
// concorrentes e, depois, interrupções e falhas.
// =====================================================================================================
#pragma once

#include "nucleo/PrintFlow.hpp"

// Devolve o id do worker-2 (para a dica "falhar-worker 2").
inline int montarDemonstracao(PrintFlow& sistema) {
    int segundoWorker = sistema.adicionarWorker("worker-2");
    // Três impressoras: 4, 2 e 1 pág/s. As duas primeiras vão para o primeiro worker (idWorker padrão = 0).
    sistema.adicionarImpressora("Laser-A", 4.0);
    sistema.adicionarImpressora("Jato-B", 2.0);
    sistema.adicionarImpressora("Matricial-C", 1.0, segundoWorker);
    // Três processos (três threads produtoras). Cada pedido: {arquivo, páginas, intervalo antes do envio}.
    sistema.criarProcesso("Financeiro", {{"balanco.xlsx", 24}, {"notas.txt", 3, 2.0}, {"relatorio.pdf", 40, 4.0}});
    sistema.criarProcesso("RH", {{"folha.pdf", 30, 0.5}, {"contrato.docx", 8, 3.0}});
    sistema.criarProcesso("Marketing", {{"banner.png", 2, 1.0}, {"catalogo.pdf", 60, 1.0}, {"flyer.pdf", 4, 2.0}});
    return segundoWorker;
}
