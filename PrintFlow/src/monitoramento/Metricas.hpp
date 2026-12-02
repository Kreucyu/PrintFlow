#pragma once

#include <map>
#include <string>
#include <vector>

#include "modelos/Processo.hpp"
#include "modelos/Worker.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "monitoramento/Relatorio.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Spooler.hpp"

struct FotoSistema {
    double agora = 0.0;
    double msReaisPorSegundo = 0.0;
    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;
    bool monitoramentoAtivo = true;
    FotoSpooler spooler;
    std::vector<FotoWorker> workers;
    std::vector<FotoProcesso> processos;
    std::vector<Evento> eventos;
    std::map<TipoEvento, long long> contagens;
    long long paginasImpressas = 0;

    long long contagem(TipoEvento tipo) const {
        const auto item = contagens.find(tipo);
        return item == contagens.end() ? 0 : item->second;
    }
};

enum class SaudeGeral { OPERANDO, DEGRADADO, OFFLINE };

inline const char* nomeDaSaude(SaudeGeral saude) {
    switch (saude) {
        case SaudeGeral::OPERANDO:  return "OPERANDO";
        case SaudeGeral::DEGRADADO: return "DEGRADADO";
        case SaudeGeral::OFFLINE:   return "OFFLINE";
    }
    return "?";
}

struct Metricas {
    SaudeGeral saude = SaudeGeral::OFFLINE;

    long long recebidos = 0;
    long long concluidos = 0;
    long long falhos = 0;
    long long rejeitados = 0;
    long long interrupcoes = 0;
    long long devolvidos = 0;
    long long reenviados = 0;
    long long quedasDeWorker = 0;
    long long recuperacoesDeWorker = 0;
    long long paginasImpressas = 0;

    int tamanhoDaFila = 0;
    int picoDaFila = 0;
    int pendentes = 0;
    int capacidade = 0;
    int emExecucao = 0;
    int naDLQ = 0;
    int impressorasAtivas = 0;
    int impressorasOcupadas = 0;
    int impressorasLivres = 0;
    int impressorasComFalha = 0;
    int workersTotal = 0;
    int workersOnline = 0;
    int workersIndisponiveis = 0;

    ResumoDeTempos tempos;
    double throughputPorMinuto = 0.0;
    double utilizacaoMedia = 0.0;
};

Metricas calcularMetricas(const FotoSistema& foto);

std::string gerarTextoPrometheus(const FotoSistema& foto, const Metricas& metricas);
