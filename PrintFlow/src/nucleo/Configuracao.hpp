#pragma once
// =============================================================================
// Configuracao — todos os "botões" do PrintFlow em um único lugar.
//
// Regra de ouro: TODA duração aqui está em SEGUNDOS SIMULADOS, exceto
// 'msReaisPorSegundoSimulado' (define a velocidade do relógio) e
// 'intervaloExportacao' (de quanto em quanto tempo REAL o arquivo do
// Prometheus é regravado). Assim, se você acelerar o relógio, timeouts e
// intervalos da simulação acompanham.
//
// Quem usa: praticamente todas as classes recebem uma referência constante
// para a Configuracao. Ninguém altera a configuração depois que o sistema
// começa a rodar (por isso não precisa de mutex).
// =============================================================================
#include <string>

// Política usada para escolher QUAL trabalho da fila sai primeiro.
// FIFO é a regra do checkpoint. SJF existe só como modo experimental
// (para comparar tempos na apresentação). Ver Escalonador::escolherTrabalho.
enum class PoliticaEscalonamento { FIFO, SJF_EXPERIMENTAL };

inline const char* nomeDaPolitica(PoliticaEscalonamento politica) {
    return politica == PoliticaEscalonamento::FIFO ? "FIFO" : "SJF (experimental)";
}

struct Configuracao {
    // ----- Relógio --------------------------------------------------------
    // Quantos milissegundos REAIS dura 1 segundo SIMULADO.
    // 100 => a simulação anda 10x mais rápido que o tempo real.
    double msReaisPorSegundoSimulado = 100.0;

    // ----- Spool (fila) ---------------------------------------------------
    // Máximo de trabalhos dentro do spool (na fila + imprimindo).
    // É o valor inicial do semáforo 'vagas' (produtor-consumidor).
    int capacidadeDoSpool = 50;

    // Quanto tempo um processo espera por uma vaga quando o spool está cheio.
    // 0  => rejeita na hora (backpressure por rejeição).
    // >0 => espera até esse tempo; se não abrir vaga, o trabalho é rejeitado.
    double esperaMaximaPorVaga = 5.0;

    // Quantas FALHAS (de impressora ou de worker) um trabalho aguenta antes
    // de ir para a Dead Letter Queue. Remoção de impressora NÃO conta como
    // falha (regra do checkpoint: o trabalho sempre volta para a fila).
    // 0 ou negativo => sem limite.
    int limiteDeFalhas = 3;

    // Política de escolha do próximo trabalho (padrão: FIFO do checkpoint).
    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;

    // ----- Workers / heartbeat (segundos simulados) -------------------------
    // Valores escolhidos para dar tempo de VER cada estado no painel durante a
    // apresentação (com o relógio padrão: DEGRADED após ~1 s real, OFFLINE
    // após ~2,5 s reais). Os testes usam valores menores.
    double intervaloHeartbeat = 2.0;   // de quanto em quanto tempo verificamos
    double limiteDegradado = 10.0;     // atraso acima disso => DEGRADED
    double timeoutOffline = 25.0;      // atraso acima disso => OFFLINE
    int heartbeatsParaRecuperar = 3;   // heartbeats seguidos em RECOVERING até ONLINE

    // ----- Observabilidade --------------------------------------------------
    int maximoDeEventosGuardados = 500;  // tamanho do histórico em memória
    bool monitoramentoAtivo = true;      // false => eventos e contadores param
    std::string arquivoDeLog;            // "" => não grava log em arquivo
    std::string arquivoPrometheus;       // "" => não exporta periodicamente
    double intervaloExportacao = 2.0;    // segundos REAIS entre exportações
};
