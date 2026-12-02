// =====================================================================================================
// ARQUIVO: Coletor.hpp
//
// O QUE É: o objeto que vive na thread "PrintFlow-Coletor". A cada 250 ms (um timer) ele tira uma FOTO
// do PrintFlow, junta os eventos novos e manda tudo num PacoteDeEstado para a janela desenhar.
//
// CONCEITOS DE SO:
//   [SO: THREAD]            roda numa thread própria, separada da janela (ver PonteNucleo::iniciar).
//   [SO: TIMER]             o QTimer é um "despertador" periódico, como a interrupção de relógio do SO.
//   [SO: TROCA DE MENSAGENS] o pacote é ENVIADO por um sinal (estadoAtualizado); não há memória
//                            compartilhada com a janela.
//   [SO: BACKPRESSURE]      se a janela ainda está desenhando o pacote anterior (guiOcupada == true), o
//                            Coletor NÃO manda outro: só acumula os eventos. Assim a fila de mensagens da
//                            janela nunca cresce sem limite (o produtor espera o consumidor).
// =====================================================================================================
#pragma once

#include <atomic>
#include <vector>

#include <QObject>

#include "gui/TiposDaPonte.hpp"

// [C++] "class QTimer;" é uma DECLARAÇÃO ANTECIPADA: avisa que o tipo existe sem incluir o arquivo dele.
//       Basta porque aqui só guardamos um PONTEIRO para QTimer (o .cpp é que inclui <QTimer>).
class QTimer;

// [C++] ": public QObject" = herança (≈ "extends QObject" / ": QObject"). Todo objeto que usa sinais e
//       slots do Qt precisa herdar de QObject e ter a macro Q_OBJECT logo no começo.
class Coletor : public QObject {
    Q_OBJECT
public:
    Coletor(int intervaloMs, std::atomic<bool>& guiOcupada);

    // Limite de eventos guardados enquanto a janela está ocupada. Passou disso, os mais antigos são
    // descartados (e contados em "eventosDescartados"). É um buffer LIMITADO, como a fila do Spooler.
    // [C++] "static constexpr" = constante de classe calculada na compilação (≈ static final / const).
    static constexpr size_t MAXIMO_DE_EVENTOS_ACUMULADOS = 5000;

// SLOTS = métodos que podem ser chamados por MENSAGEM vinda de outra thread. Eles sempre rodam na
// thread do Coletor, uma de cada vez (o laço de eventos da thread executa uma mensagem por vez).
public slots:
    void iniciar();                              // cria e liga o timer (já dentro da thread do Coletor)
    void definirSimulacao(SimulacaoPtr nova);    // passa a observar outra simulação
    void parar();                                // desliga o timer e solta a simulação

// SINAIS = mensagens que este objeto ENVIA. O Qt entrega cada uma na fila de eventos de quem estiver
// conectado (aqui, a PonteNucleo, que mora na thread da janela).
// [C++] Sinais não têm corpo escrito por nós; o Qt gera o código (ferramenta "moc").
signals:
    void estadoAtualizado(PacotePtr pacote);
    void parado();

private:
    void coletar();   // chamado a cada "tique" do timer

    const int intervaloMs;
    // [C++] "&" = REFERÊNCIA: este campo é um apelido para a variável guiOcupada que mora na PonteNucleo.
    //       As duas threads olham para a MESMA variável atômica (é a única coisa compartilhada).
    std::atomic<bool>& guiOcupada;
    QTimer* timer = nullptr;
    SimulacaoPtr simulacao;                    // a simulação observada (pode ser nula)
    long long ultimaSequencia = 0;             // número do último evento já lido (para pedir só os novos)
    std::vector<Evento> eventosAcumulados;     // eventos esperando a janela ficar livre
    long long perdidosAcumulados = 0;
    long long descartadosAcumulados = 0;
};
