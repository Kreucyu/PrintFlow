// =====================================================================================================
// ARQUIVO: Configuracao.hpp
//
// O QUE É:
//   Todos os "botões de ajuste" da simulação num lugar só: velocidade do relógio, capacidade do spool,
//   limite de falhas, política de escalonamento, tempos do heartbeat etc. A CLI (opções da linha de
//   comando) e a GUI (diálogo "Nova simulação") preenchem esta struct e a entregam ao PrintFlow.
//
// CONCEITOS DE SO: [SO: ESCALONAMENTO] (a política FIFO/SJF) e [SO: TOLERÂNCIA A FALHAS] (heartbeat).
// =====================================================================================================
#pragma once

#include <string>

// [SO: ESCALONAMENTO] Qual trabalho da fila sai primeiro:
//   FIFO             = o primeiro que chegou (pedido no checkpoint; é o padrão).
//   SJF_EXPERIMENTAL = "Shortest Job First": o que tem MENOS páginas restantes. Só para comparação
//                      (pode causar starvation: um trabalho grande pode esperar para sempre).
// [C++] "enum class" ≈ enum do Java/C#: os valores são acessados como PoliticaEscalonamento::FIFO.
enum class PoliticaEscalonamento { FIFO, SJF_EXPERIMENTAL };

// Nome legível da política (para mensagens e telas).
// [C++] "inline" permite escrever a função inteira no .hpp sem dar erro de "função definida duas vezes"
//       quando vários .cpp incluem este arquivo. "const char*" é um texto fixo (string literal ao estilo C).
inline const char* nomeDaPolitica(PoliticaEscalonamento politica) {
    return politica == PoliticaEscalonamento::FIFO ? "FIFO" : "SJF (experimental)";
}

// [C++] Os valores depois do "=" são os valores PADRÃO de cada campo (como inicializar um campo em Java/C#).
struct Configuracao {
    // Velocidade do relógio simulado: quantos milissegundos REAIS valem 1 segundo SIMULADO.
    // 100 => 1 s simulado passa em 0,1 s real (a simulação anda 10x mais rápido que o tempo real).
    double msReaisPorSegundoSimulado = 100.0;

    // [SO: SEMÁFORO] Quantos trabalhos cabem no spool ao mesmo tempo. É o valor inicial do semáforo "vagas".
    int capacidadeDoSpool = 50;

    // Quanto tempo (simulado) um processo espera por vaga com o spool cheio antes de desistir.
    double esperaMaximaPorVaga = 5.0;

    // Quantas falhas um trabalho aguenta antes de ir para a DLQ. Zero ou negativo = "sem limite".
    int limiteDeFalhas = 3;

    PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO;

    // [SO: TOLERÂNCIA A FALHAS] Detecção de worker com problema por TIMEOUT de heartbeat (segundos simulados):
    double intervaloHeartbeat = 2.0;      // de quanto em quanto tempo o verificador confere os workers
    double limiteDegradado = 10.0;        // sem heartbeat há mais que isso => DEGRADED (não recebe trabalho novo)
    double timeoutOffline = 25.0;         // sem heartbeat há mais que isso => OFFLINE (trabalhos voltam à fila)
    int heartbeatsParaRecuperar = 3;      // heartbeats seguidos para sair de RECOVERING e voltar a ONLINE

    // Monitoramento e exportação de métricas.
    int maximoDeEventosGuardados = 500;   // tamanho do histórico de eventos em memória
    bool monitoramentoAtivo = true;       // liga/desliga a coleta (o sistema funciona igual sem ela)
    std::string arquivoDeLog;             // vazio = sem arquivo de log
    std::string arquivoPrometheus;        // vazio = sem exportação para o Prometheus
    double intervaloExportacao = 2.0;     // de quanto em quanto tempo (real) exporta as métricas
};
