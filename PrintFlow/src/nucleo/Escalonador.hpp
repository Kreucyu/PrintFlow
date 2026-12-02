// =====================================================================================================
// ARQUIVO: Escalonador.hpp
//
// O QUE É:
//   O Escalonador é UMA thread que fica em laço: espera ter trabalho na fila, espera ter impressora livre,
//   escolhe a impressora, tira o trabalho da fila e entrega para ela.
//
// CONCEITOS DE SO:
//   [SO: ESCALONAMENTO]        decide a ordem de atendimento (FIFO) e qual impressora usa (a mais rápida).
//   [SO: PRODUTOR-CONSUMIDOR]  é o CONSUMIDOR da fila do Spooler.
//   [SO: THREAD]               roda numa thread própria (std::thread).
//   Analogia: é o "dispatcher" do SO, que tira um processo da fila de prontos e o coloca numa CPU. Aqui as
//   "CPUs" são as impressoras: várias impressoras, uma fila só (exige exclusão mútua no despacho).
// =====================================================================================================
#pragma once

#include <cstddef>
#include <deque>
#include <thread>   // std::thread ≈ java.lang.Thread / System.Threading.Thread
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "nucleo/Configuracao.hpp"

// [C++] "Declarações antecipadas" (forward declarations): avisam ao compilador que essas classes existem,
//       sem incluir o arquivo delas. Basta isso quando só usamos referências/ponteiros para elas aqui.
class Spooler;
class GerenciadorImpressoras;
class Monitoramento;

// Dados mínimos de uma impressora livre para a decisão "qual impressora usar".
struct OpcaoDeImpressora {
    int id = 0;
    double velocidade = 0.0;   // páginas por segundo
};

class Escalonador {
public:
    Escalonador(Spooler& spooler, GerenciadorImpressoras& gerenciador, Monitoramento& monitor,
                PoliticaEscalonamento politica);
    // [C++] "~Escalonador()" é o DESTRUTOR: roda automaticamente quando o objeto é destruído. Não existe
    //       igual no Java; o mais parecido é Dispose() (C#) / close() (Java), só que aqui é chamado SEMPRE,
    //       na hora certa, sem precisar de "using"/"try-with-resources".
    ~Escalonador();

    void iniciar();          // cria a thread (≈ new Thread(...).start())
    void aguardarTermino();  // [SO: JOIN] espera a thread terminar (≈ thread.join() / thread.Join())

    // [SO: ESCALONAMENTO] As duas decisões, como funções "puras" (sem estado), fáceis de testar.
    // [C++] "static" = método da classe, não do objeto (igual ao static do Java/C#).
    // Qual posição da fila sai: FIFO -> 0 (a primeira); SJF -> a de menos páginas restantes.
    static size_t escolherTrabalho(const std::deque<TrabalhoImpressao>& fila, PoliticaEscalonamento politica);
    // Qual impressora livre recebe: a MAIS RÁPIDA; empate -> a de menor id.
    static size_t escolherImpressora(const std::vector<OpcaoDeImpressora>& livres);

private:
    void executar();   // o laço da thread do escalonador

    Spooler& spooler;
    GerenciadorImpressoras& gerenciador;
    Monitoramento& monitor;
    const PoliticaEscalonamento politica;
    std::thread thread;   // a thread do escalonador (vazia até iniciar() ser chamado)
};
