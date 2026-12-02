// =====================================================================================================
// ARQUIVO: Metricas.hpp
//
// O QUE É:
//   FotoSistema = uma fotografia (cópia) do sistema INTEIRO num instante: spool, workers, impressoras,
//                 processos, eventos e contagens. É o que a CLI e a GUI mostram.
//   Metricas    = os números calculados a partir dessa foto (recebidos, concluídos, ocupação, saúde...).
//   O cálculo é o MESMO para a CLI, para a GUI e para o Prometheus (uma regra só, num lugar só).
//
// Por que trabalhar com fotos? Porque a foto é uma CÓPIA: quem desenha a tela pode demorar o quanto quiser
// sem segurar nenhuma trava do núcleo (as threads do simulador continuam trabalhando normalmente).
// =====================================================================================================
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
    double agora = 0.0;                            // relógio simulado no momento da foto
    double msReaisPorSegundo = 0.0;
    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;
    bool monitoramentoAtivo = true;
    FotoSpooler spooler;
    std::vector<FotoWorker> workers;
    std::vector<FotoProcesso> processos;
    std::vector<Evento> eventos;                   // os eventos mais recentes
    std::map<TipoEvento, long long> contagens;     // quantos eventos de cada tipo
    long long paginasImpressas = 0;

    // Quantos eventos de um tipo houve (0 se nenhum).
    // [C++] map.find(chave) devolve a posição; "== contagens.end()" = não achou. "item->second" = o valor
    //       (no map, cada item é um par: ->first é a chave e ->second é o valor). ≈ map.getOrDefault(tipo, 0).
    long long contagem(TipoEvento tipo) const {
        const auto item = contagens.find(tipo);
        return item == contagens.end() ? 0 : item->second;
    }
};

// Saúde geral do sistema (mostrada no topo da GUI e no painel da CLI).
//   OPERANDO  = tudo normal
//   DEGRADADO = funciona, mas com problemas (worker fora de ONLINE, impressora com falha ou trabalho na DLQ)
//   OFFLINE   = nenhuma impressora utilizável: os trabalhos esperam na fila (nada se perde)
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

    // CONTADORES (só aumentam), tirados das contagens de eventos.
    long long recebidos = 0;            // trabalhos aceitos pelo spool
    long long concluidos = 0;
    long long falhos = 0;               // foram para a DLQ
    long long rejeitados = 0;           // não conseguiram vaga ([SO: BACKPRESSURE])
    long long interrupcoes = 0;
    long long devolvidos = 0;           // voltaram para a fila depois de interrompidos
    long long reenviados = 0;           // saíram da DLQ
    long long quedasDeWorker = 0;       // vezes que um worker ficou OFFLINE
    long long recuperacoesDeWorker = 0;
    long long paginasImpressas = 0;

    // MEDIDORES (sobem e descem): o estado de agora.
    int tamanhoDaFila = 0;              // trabalhos PRONTO
    int picoDaFila = 0;
    int pendentes = 0;                  // ocupação do spool (fila + imprimindo)
    int capacidade = 0;
    int emExecucao = 0;                 // trabalhos imprimindo agora
    int naDLQ = 0;
    int impressorasAtivas = 0;          // cadastradas e não encerrando
    int impressorasOcupadas = 0;
    int impressorasLivres = 0;          // utilizáveis e sem trabalho
    int impressorasComFalha = 0;
    int workersTotal = 0;
    int workersOnline = 0;
    int workersIndisponiveis = 0;       // DEGRADED, OFFLINE ou RECOVERING

    ResumoDeTempos tempos;              // espera e retorno médios ([SO: ESCALONAMENTO])
    double throughputPorMinuto = 0.0;   // trabalhos concluídos por minuto simulado
    double utilizacaoMedia = 0.0;       // média da utilização das impressoras ativas
};

// Calcula as métricas a partir de uma foto (função "pura": só lê a foto).
Metricas calcularMetricas(const FotoSistema& foto);

// Gera o texto no formato do Prometheus (ferramenta de monitoramento que lê métricas de um arquivo/URL).
std::string gerarTextoPrometheus(const FotoSistema& foto, const Metricas& metricas);
