#pragma once
// =============================================================================
// Coletor — a thread que LÊ o núcleo e entrega fotos prontas para a GUI.
//
// Vive na sua própria QThread. A cada 'intervaloMs':
//   1. chama simulacao->sistema.foto()          (cópia; trava os mutexes do
//      núcleo só durante a cópia — quem trava é ESTA thread, nunca a GUI);
//   2. calcula as métricas com calcularMetricas  (a mesma função da CLI);
//   3. busca os eventos novos (eventosDesde);
//   4. empacota tudo num PacoteDeEstado imutável e emite o sinal.
//
// BACKPRESSURE (de novo!): se a GUI ainda está desenhando o pacote anterior
// (flag 'guiOcupada'), o Coletor não manda outro. Ele só guarda os eventos
// novos para o próximo pacote. Assim a fila de mensagens da GUI nunca cresce
// sem limite.
//
// EVENTOS PERDIDOS: nada se perde em silêncio. Há dois limites, contados
// separadamente no pacote:
//   eventosPerdidos    : o NÚCLEO já tinha descartado (histórico em memória cheio);
//   eventosDescartados : o COLETOR descartou os mais antigos porque passou de
//                        MAXIMO_DE_EVENTOS_ACUMULADOS esperando a GUI.
//
// O Coletor só LÊ. Ele nunca altera o sistema.
// =============================================================================
#include <atomic>
#include <vector>

#include <QObject>

#include "gui/TiposDaPonte.hpp"

class QTimer;

class Coletor : public QObject {
    Q_OBJECT
public:
    Coletor(int intervaloMs, std::atomic<bool>& guiOcupada);

    static constexpr size_t MAXIMO_DE_EVENTOS_ACUMULADOS = 5000;

public slots:
    void iniciar();                                  // cria o timer (já na thread do Coletor)
    void definirSimulacao(SimulacaoPtr nova);        // troca a simulação observada
    void parar();                                    // para o timer e solta a simulação

signals:
    void estadoAtualizado(PacotePtr pacote);
    void parado();

private:
    void coletar();

    const int intervaloMs;
    std::atomic<bool>& guiOcupada;  // true enquanto a GUI processa o último pacote
    QTimer* timer = nullptr;
    SimulacaoPtr simulacao;         // referência compartilhada com o Executor
    long long ultimaSequencia = 0;  // último evento já entregue
    std::vector<Evento> eventosAcumulados;  // guardados enquanto a GUI estava ocupada
    long long perdidosAcumulados = 0;     // descartados pelo núcleo
    long long descartadosAcumulados = 0;  // descartados aqui
};
