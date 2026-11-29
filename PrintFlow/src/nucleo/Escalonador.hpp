#pragma once
// =============================================================================
// Escalonador — decide QUAL trabalho sai da fila e PARA QUAL impressora vai.
//
// Regras (checkpoint):
//   1. FIFO: o trabalho que chegou primeiro é o primeiro a ser DESPACHADO.
//   2. Com mais de uma impressora livre, a MAIS RÁPIDA pega o trabalho.
//   (Empate de velocidade: a de menor id, ou seja, a cadastrada primeiro.)
//
// Cuidado para não confundir as duas regras: a impressora rápida escolhe
// ENTRE AS IMPRESSORAS, nunca entre os trabalhos. O trabalho é sempre o da
// frente da fila. Um trabalho pequeno pode TERMINAR antes de um grande que
// foi despachado antes dele, mas nunca é DESPACHADO antes dele.
//
// O escalonador tem a sua própria thread, que repete para sempre:
//     DOWN(trabalhosProntos)          -> espera existir trabalho
//     espera impressora livre         -> variável de condição do registro
//     escolhe impressora + trabalho   -> regras acima
//     entrega o trabalho              -> a impressora começa a imprimir
//
// As regras são funções ESTÁTICAS e PURAS (sem threads, sem travas). Por isso
// a SimulacaoDeterministica usa exatamente as mesmas funções para validar os
// números do checkpoint.
//
// Por que não usamos o padrão Strategy? Só existem duas políticas (FIFO e um
// SJF experimental). Um 'if' dentro de escolherTrabalho() é mais fácil de ler
// do que uma hierarquia de classes. Se um dia houver várias políticas, aí
// sim valeria a pena transformar em Strategy.
// =============================================================================
#include <cstddef>
#include <deque>
#include <thread>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "nucleo/Configuracao.hpp"

class Spooler;
class GerenciadorImpressoras;
class Monitoramento;

// O que o escalonador precisa saber de uma impressora para escolher.
struct OpcaoDeImpressora {
    int id = 0;
    double velocidade = 0.0;
};

class Escalonador {
public:
    Escalonador(Spooler& spooler, GerenciadorImpressoras& gerenciador, Monitoramento& monitor,
                PoliticaEscalonamento politica);
    ~Escalonador();

    void iniciar();          // cria a thread
    void aguardarTermino();  // join

    // ----- Regras puras (também usadas pela SimulacaoDeterministica) --------
    // Posição, na fila, do próximo trabalho a despachar.
    static size_t escolherTrabalho(const std::deque<TrabalhoImpressao>& fila, PoliticaEscalonamento politica);
    // Posição, no vetor, da impressora que deve receber o trabalho.
    static size_t escolherImpressora(const std::vector<OpcaoDeImpressora>& livres);

private:
    void executar();             // corpo da thread
    bool despacharUmTrabalho();  // um ciclo completo; false = encerrar

    Spooler& spooler;
    GerenciadorImpressoras& gerenciador;
    Monitoramento& monitor;
    const PoliticaEscalonamento politica;
    std::thread thread;
};
