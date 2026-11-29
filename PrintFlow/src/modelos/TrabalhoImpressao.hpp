#pragma once
// =============================================================================
// TrabalhoImpressao — o pedido de impressão (o "job").
//
// ANALOGIA DIDÁTICA (não é literal!): o trabalho guarda tudo que o spool
// precisa saber sobre um pedido, assim como o PCB guarda tudo que o SO precisa
// saber sobre um processo. Um trabalho NÃO é um processo do sistema
// operacional; ele só passa por estados parecidos.
//
// Ciclo de estados (o mesmo do checkpoint):
//
//    PRONTO ──despacha──> IMPRIMINDO ──termina──> CONCLUIDO
//      ^                      │
//      └──── interrupção ─────┘   (impressora removida ou com falha)
//
//    Extensão: se as FALHAS passarem do limite, IMPRIMINDO ──> FALHOU (DLQ).
//
// Onde o trabalho "mora"? SEMPRE em exatamente um lugar:
//    fila do Spooler -> uma Impressora -> (concluídos | fila de novo | DLQ)
// Ele é MOVIDO entre esses lugares, nunca compartilhado. É por isso que duas
// impressoras nunca imprimem o mesmo trabalho ao mesmo tempo: quem tirou o
// trabalho da fila é o único dono dele.
// =============================================================================
#include <string>

enum class EstadoTrabalho { PRONTO, IMPRIMINDO, CONCLUIDO, FALHOU };

inline const char* nomeDoEstado(EstadoTrabalho estado) {
    switch (estado) {
        case EstadoTrabalho::PRONTO:     return "PRONTO";
        case EstadoTrabalho::IMPRIMINDO: return "IMPRIMINDO";
        case EstadoTrabalho::CONCLUIDO:  return "CONCLUIDO";
        case EstadoTrabalho::FALHOU:     return "FALHOU";
    }
    return "?";
}

// Por que um trabalho saiu da impressora antes de terminar.
// Funciona como a "causa" de uma interrupção.
enum class MotivoInterrupcao {
    NENHUM,                 // não houve interrupção
    REMOCAO_DA_IMPRESSORA,  // checkpoint: impressora removida ocupada
    FALHA_DA_IMPRESSORA,    // extensão: atolamento/defeito simulado
    FALHA_DO_WORKER,        // extensão: worker ficou OFFLINE (sem heartbeat)
    ENCERRAMENTO            // o sistema inteiro está sendo desligado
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

// Só falhas contam para o limite da DLQ. Remoção e encerramento são ações
// administrativas: o trabalho volta para a fila sem "culpa".
inline bool contaComoFalha(MotivoInterrupcao motivo) {
    return motivo == MotivoInterrupcao::FALHA_DA_IMPRESSORA ||
           motivo == MotivoInterrupcao::FALHA_DO_WORKER;
}

struct TrabalhoImpressao {
    // ----- Identificação ---------------------------------------------------
    int id = 0;                 // único, crescente (ordem de chegada)
    int idProcesso = 0;         // quem pediu
    std::string nomeProcesso;
    std::string nomeArquivo;

    // ----- Páginas (o "checkpoint por página") ------------------------------
    int totalPaginas = 0;
    int paginasRestantes = 0;   // só diminui quando a página é CONFIRMADA
    EstadoTrabalho estado = EstadoTrabalho::PRONTO;

    // ----- Tempos, em segundos SIMULADOS (-1 = ainda não aconteceu) ---------
    double chegada = 0.0;          // entrou no spool
    double inicio = -1.0;          // primeira vez que começou a imprimir
    double fim = -1.0;             // concluiu
    double entrouNaFilaEm = 0.0;   // última vez que entrou (ou voltou) para a fila
    double esperaAcumulada = 0.0;  // soma de TODOS os períodos em PRONTO
    double entrouNaDLQEm = -1.0;   // quando foi para a DLQ (-1 = nunca)

    // ----- Recuperação ------------------------------------------------------
    int interrupcoes = 0;       // quantas vezes voltou da impressora para a fila
    int falhas = 0;             // interrupções causadas por falha (limite da DLQ)
    std::string impressora;     // impressora atual (ou a última que o imprimiu)
    std::string motivoDaFalha;  // preenchido quando vai para a DLQ

    int paginasImpressas() const { return totalPaginas - paginasRestantes; }

    // Espera = tempo total em PRONTO (inclui esperas depois de interrupções).
    // Sem interrupção, isso é exatamente "início - chegada".
    double tempoDeEspera() const { return esperaAcumulada; }

    // Retorno (turnaround) = do momento em que chegou até concluir.
    double tempoDeRetorno() const { return fim - chegada; }
};
