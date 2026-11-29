#pragma once
// =============================================================================
// Metricas — transforma uma "foto" do sistema em números (como o Prometheus).
//
// Dois tipos de métrica (mesma ideia do Prometheus):
//   CONTADOR (counter): só cresce. Ex.: total de trabalhos concluídos.
//                       Vem das contagens de EVENTOS do Monitoramento.
//   MEDIDOR  (gauge)  : sobe e desce. Ex.: tamanho atual da fila.
//                       Vem do ESTADO ATUAL (fotos do Spooler e do Gerenciador).
//
// Nada aqui é inventado ou fixo no código: tudo é calculado a partir do que
// realmente aconteceu no sistema.
//
// A FotoSistema é montada componente por componente (Spooler, depois
// Gerenciador...). Entre uma cópia e outra pode passar um instante, então
// um trabalho em trânsito pode aparecer de forma levemente diferente. É o
// mesmo que acontece quando o Prometheus "raspa" (scrape) um sistema real.
// =============================================================================
#include <map>
#include <string>
#include <vector>

#include "modelos/Processo.hpp"
#include "modelos/Worker.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "monitoramento/Relatorio.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Spooler.hpp"

// Tudo que a interface e a exportação precisam, copiado em um instante.
struct FotoSistema {
    double agora = 0.0;  // segundos simulados
    double msReaisPorSegundo = 0.0;
    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;
    bool monitoramentoAtivo = true;
    FotoSpooler spooler;
    std::vector<FotoWorker> workers;
    std::vector<FotoProcesso> processos;
    std::vector<Evento> eventos;                 // os mais recentes
    std::map<TipoEvento, long long> contagens;   // contadores por tipo de evento
    long long paginasImpressas = 0;
};

// Saúde geral do sistema (mesma regra para a CLI e para a GUI):
//   OFFLINE   : nenhuma impressora utilizável (DISPONIVEL/IMPRIMINDO em worker
//               ONLINE). Os trabalhos só esperam na fila.
//   DEGRADADO : funciona, mas há worker fora de ONLINE, impressora com falha
//               ou trabalho na DLQ.
//   OPERANDO  : tudo normal.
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
    // ----- Saúde ------------------------------------------------------------------
    SaudeGeral saude = SaudeGeral::OFFLINE;
    int impressorasUtilizaveis = 0;  // DISPONIVEL ou IMPRIMINDO em worker ONLINE

    // ----- Contadores (a partir dos eventos) ---------------------------------
    long long recebidos = 0;
    long long concluidos = 0;
    long long falhos = 0;           // enviados para a DLQ
    long long rejeitados = 0;       // backpressure
    long long interrupcoes = 0;
    long long devolvidos = 0;       // voltaram para a fila (recuperação de trabalho)
    long long reenviados = 0;       // tirados da DLQ manualmente
    long long quedasDeWorker = 0;
    long long recuperacoesDeWorker = 0;
    long long paginasImpressas = 0;

    // ----- Medidores (estado atual) ----------------------------------------------
    int tamanhoDaFila = 0;
    int picoDaFila = 0;
    int pendentes = 0;              // dentro do spool: fila + imprimindo
    int capacidade = 0;
    int emExecucao = 0;
    int naDLQ = 0;
    int impressorasAtivas = 0;
    int impressorasOcupadas = 0;
    int impressorasLivres = 0;      // DISPONIVEL em worker ONLINE
    int impressorasComFalha = 0;
    int workersTotal = 0;
    int workersOnline = 0;
    int workersIndisponiveis = 0;   // DEGRADED, OFFLINE ou RECOVERING

    // ----- Desempenho -------------------------------------------------------------
    ResumoDeTempos tempos;          // espera média, retorno médio, tempo total
    double throughputPorMinuto = 0.0;  // trabalhos concluídos por minuto simulado
    double utilizacaoMedia = 0.0;      // média da utilização das impressoras ativas
};

Metricas calcularMetricas(const FotoSistema& foto);

// Texto no formato de exposição do Prometheus (text/plain; version=0.0.4).
std::string gerarTextoPrometheus(const FotoSistema& foto, const Metricas& metricas);
