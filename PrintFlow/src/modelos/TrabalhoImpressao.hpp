// =====================================================================================================
// ARQUIVO: TrabalhoImpressao.hpp
//
// O QUE É:
//   Um TRABALHO DE IMPRESSÃO: um arquivo que um processo mandou imprimir. Guarda a identificação, o
//   estado, as páginas que faltam e os tempos (chegada, início, fim, espera).
//
// CONCEITOS DE SO:
//   [SO: PCB] é uma ANALOGIA com o PCB (Process Control Block): assim como o SO guarda id, estado e tempos
//             de cada processo, o spool guarda isso de cada trabalho. (Um trabalho NÃO é um processo: não
//             tem registradores nem memória própria. Ver doc 13.)
//   [SO: ESTADOS] PRONTO -> IMPRIMINDO -> CONCLUÍDO, e IMPRIMINDO -> PRONTO quando é interrompido
//             (parecido com "pronto -> executando -> terminado" e a preempção de processos).
// =====================================================================================================
#pragma once

#include <string>

// [SO: ESTADOS] Os estados de um trabalho.
//   PRONTO     = está na fila esperando uma impressora (≈ processo PRONTO esperando a CPU)
//   IMPRIMINDO = uma impressora está trabalhando nele (≈ processo EXECUTANDO)
//   CONCLUIDO  = todas as páginas foram impressas (≈ processo TERMINADO)
//   FALHOU     = falhou vezes demais e foi para a DLQ
enum class EstadoTrabalho { PRONTO, IMPRIMINDO, CONCLUIDO, FALHOU };

// Nome do estado em texto. [C++] O "switch" funciona como no Java/C#. O "return "?"" no fim só existe para
// o compilador não reclamar de "função sem retorno" (nunca é alcançado na prática).
inline const char* nomeDoEstado(EstadoTrabalho estado) {
    switch (estado) {
        case EstadoTrabalho::PRONTO:     return "PRONTO";
        case EstadoTrabalho::IMPRIMINDO: return "IMPRIMINDO";
        case EstadoTrabalho::CONCLUIDO:  return "CONCLUIDO";
        case EstadoTrabalho::FALHOU:     return "FALHOU";
    }
    return "?";
}

// [SO: INTERRUPÇÃO] Por que um trabalho foi interrompido no meio da impressão.
enum class MotivoInterrupcao {
    NENHUM,                  // não houve interrupção
    REMOCAO_DA_IMPRESSORA,   // o usuário removeu a impressora (não é falha)
    FALHA_DA_IMPRESSORA,     // falha simulada na impressora (ex.: papel atolado)
    FALHA_DO_WORKER,         // o worker (máquina) da impressora ficou OFFLINE
    ENCERRAMENTO             // o sistema está sendo encerrado (não é falha)
};

inline const char* nomeDoMotivo(MotivoInterrupcao motivo) {
    switch (motivo) {
        case MotivoInterrupcao::NENHUM:                return "nenhum";
        case MotivoInterrupcao::REMOCAO_DA_IMPRESSORA: return "impressora removida";
        case MotivoInterrupcao::FALHA_DA_IMPRESSORA:   return "falha da impressora";
        case MotivoInterrupcao::FALHA_DO_WORKER:       return "worker offline";
        case MotivoInterrupcao::ENCERRAMENTO:          return "encerramento do sistema";
    }
    return "?";
}

// [SO: TOLERÂNCIA A FALHAS] Só falhas de verdade contam para mandar o trabalho à DLQ.
// Remover uma impressora ou encerrar o sistema interrompe o trabalho, mas não é culpa dele.
inline bool contaComoFalha(MotivoInterrupcao motivo) {
    return motivo == MotivoInterrupcao::FALHA_DA_IMPRESSORA ||
           motivo == MotivoInterrupcao::FALHA_DO_WORKER;
}

// [C++] IMPORTANTE para quem vem de Java/C#: em C++ uma struct/classe é um VALOR. Escrever
//       "TrabalhoImpressao b = a;" COPIA todos os campos (não é outra referência para o mesmo objeto).
//       Por isso o trabalho pode "viajar" entre fila, impressora e listas: quem o tem, tem a sua cópia.
struct TrabalhoImpressao {
    // Identificação.
    int id = 0;                  // J1, J2, ... (gerado pelo Spooler)
    int idProcesso = 0;          // quem mandou imprimir
    std::string nomeProcesso;
    std::string nomeArquivo;

    // Progresso. [SO: CHECKPOINT] "paginasRestantes" só diminui quando uma página é CONFIRMADA.
    // Se o trabalho for interrompido, ele volta à fila só com as páginas que faltam.
    int totalPaginas = 0;
    int paginasRestantes = 0;
    EstadoTrabalho estado = EstadoTrabalho::PRONTO;

    // Tempos, em segundos SIMULADOS. -1 significa "ainda não aconteceu".
    double chegada = 0.0;          // quando entrou no spool
    double inicio = -1.0;          // quando começou a imprimir pela primeira vez
    double fim = -1.0;             // quando concluiu
    double entrouNaFilaEm = 0.0;   // última vez que entrou na fila (para somar a espera)
    double esperaAcumulada = 0.0;  // tempo total em PRONTO (somando todas as vezes que esperou na fila)
    double entrouNaDLQEm = -1.0;   // quando foi para a DLQ

    // Contabilidade de interrupções e falhas.
    int interrupcoes = 0;          // quantas vezes foi interrompido (qualquer motivo)
    int falhas = 0;                // quantas dessas interrupções foram FALHAS (contam para a DLQ)
    std::string impressora;        // última impressora que pegou o trabalho
    std::string motivoDaFalha;     // preenchido quando vai para a DLQ

    // [C++] Métodos "const": só calculam, não alteram o trabalho.
    int paginasImpressas() const { return totalPaginas - paginasRestantes; }

    // [SO: ESCALONAMENTO] Tempo de ESPERA = tempo total na fila (estado PRONTO).
    double tempoDeEspera() const { return esperaAcumulada; }

    // [SO: ESCALONAMENTO] Tempo de RETORNO (turnaround) = fim - chegada.
    double tempoDeRetorno() const { return fim - chegada; }
};
