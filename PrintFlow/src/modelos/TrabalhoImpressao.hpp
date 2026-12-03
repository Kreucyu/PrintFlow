#pragma once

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

enum class MotivoInterrupcao {
    NENHUM,
    REMOCAO_DA_IMPRESSORA,
    FALHA_DA_IMPRESSORA,
    FALHA_DO_WORKER,
    ENCERRAMENTO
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

inline bool contaComoFalha(MotivoInterrupcao motivo) {
    return motivo == MotivoInterrupcao::FALHA_DA_IMPRESSORA ||
           motivo == MotivoInterrupcao::FALHA_DO_WORKER;
}

struct TrabalhoImpressao {
    int id = 0;
    int idProcesso = 0;
    std::string nomeProcesso;
    std::string nomeArquivo;

    int totalPaginas = 0;
    int paginasRestantes = 0;
    EstadoTrabalho estado = EstadoTrabalho::PRONTO;

    double chegada = 0.0;
    double inicio = -1.0;
    double fim = -1.0;
    double entrouNaFilaEm = 0.0;
    double esperaAcumulada = 0.0;
    double entrouNaDLQEm = -1.0;

    int interrupcoes = 0;
    int falhas = 0;
    std::string impressora;
    std::string motivoDaFalha;

    int paginasImpressas() const { return totalPaginas - paginasRestantes; }

    double tempoDeEspera() const { return esperaAcumulada; }

    double tempoDeRetorno() const { return fim - chegada; }
};
