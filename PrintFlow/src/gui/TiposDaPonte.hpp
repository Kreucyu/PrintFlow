// =====================================================================================================
// ARQUIVO: TiposDaPonte.hpp
//
// O QUE É: os "tipos de mensagem" que circulam entre as threads da GUI e o núcleo (a "ponte").
//
// COMO A GUI CONVERSA COM O NÚCLEO (visão geral, vale para Coletor, Executor e PonteNucleo):
//
//      Thread da GUI (janela)          Thread "Executor"               Thread "Coletor"
//      ----------------------          -----------------               ----------------
//      usuário clica um botão  --->    executa o comando no            a cada 250 ms tira uma FOTO
//      (vira uma MENSAGEM)             PrintFlow (pode demorar)        do sistema e manda um PACOTE
//      recebe "comando concluído" <--- devolve o resultado  ------>    para a janela desenhar
//
// A janela NUNCA mexe no PrintFlow diretamente. Ela só envia e recebe MENSAGENS. Assim:
//   - a janela nunca "congela" esperando uma trava (mutex) do núcleo;
//   - não existe memória compartilhada entre a janela e o núcleo, só cópias (as fotos).
//
// CONCEITOS DE SO:
//   [SO: TROCA DE MENSAGENS] é a outra forma clássica de comunicação entre processos/threads (IPC),
//   além da memória compartilhada. No livro: Send(destino, msg) e Receive(origem, msg).
//   No Qt: "emit sinal(...)" = Send; o "slot" que roda na thread de destino = Receive.
//   Uma conexão "Qt::QueuedConnection" coloca a mensagem na FILA DE EVENTOS da thread de destino
//   (como uma caixa postal / mailbox). Cada thread do Qt tem um laço de eventos que tira uma mensagem
//   por vez dessa fila. Isso é, de novo, um PRODUTOR-CONSUMIDOR, só que pronto, feito pelo Qt.
// =====================================================================================================
#pragma once

#include <atomic>       // std::atomic (variável atômica, ≈ AtomicBoolean do Java)
#include <functional>   // std::function (≈ Func<> do C# / interface funcional do Java)
#include <memory>       // std::shared_ptr e std::weak_ptr
#include <vector>

#include <QMetaType>    // para o Qt saber "carregar" nossos tipos dentro de mensagens entre threads
#include <QString>      // a string do Qt (≈ String). O Qt usa QString; o núcleo usa std::string.

#include "monitoramento/Metricas.hpp"
#include "nucleo/PrintFlow.hpp"

// Uma simulação = um PrintFlow inteiro (o "sistema") + um número para identificá-la.
// A GUI pode criar várias simulações ao longo do tempo ("Nova simulação"); cada uma tem um id.
struct Simulacao {
    Simulacao(int numero, const Configuracao& config) : id(numero), sistema(config) {}

    const int id;
    PrintFlow sistema;
    // [SO: ATÔMICO] escrita pela thread Executor e lida pela thread Coletor, sem mutex.
    std::atomic<bool> encerrada{false};
};
// [C++] shared_ptr = ponteiro com CONTADOR de donos (≈ uma referência normal do Java/C#: o objeto só é
//       destruído quando ninguém mais aponta para ele). Executor e Coletor seguram a MESMA simulação.
//       weak_ptr = referência "fraca" (≈ WeakReference do Java/C#): observa sem manter o objeto vivo.
//       "using X = Y;" cria um apelido de tipo (≈ "using X = Y;" do C#).
using SimulacaoPtr = std::shared_ptr<Simulacao>;
using SimulacaoFraca = std::weak_ptr<Simulacao>;

// A MENSAGEM que o Coletor manda para a janela a cada 250 ms: tudo o que a tela precisa desenhar.
// É uma CÓPIA do estado (foto), então a janela pode ler à vontade sem nenhuma trava.
struct PacoteDeEstado {
    int idSimulacao = 0;
    bool simulacaoEncerrada = false;
    Configuracao configuracao;
    FotoSistema foto;                   // cópia de fila, impressoras, workers, processos, DLQ...
    Metricas metricas;                  // números já calculados a partir da foto
    std::vector<Evento> eventosNovos;   // só os eventos que chegaram desde o último pacote
    long long eventosPerdidos = 0;      // eventos que saíram do buffer do Monitoramento antes de serem lidos
    long long eventosDescartados = 0;   // eventos jogados fora pelo Coletor porque a janela estava ocupada demais
};
// "const" no tipo apontado: depois de enviado, NINGUÉM pode alterar o pacote (mensagem imutável).
// Isso é o que torna seguro passar o mesmo objeto de uma thread para outra.
using PacotePtr = std::shared_ptr<const PacoteDeEstado>;

// A RESPOSTA de um comando: deu certo ou não, e uma mensagem para mostrar ao usuário.
struct ResultadoComando {
    bool ok = true;
    QString mensagem;

    // [C++] "static" = método de fábrica, igual em Java/C#. "{true, texto}" monta o struct campo a campo.
    static ResultadoComando sucesso(const QString& texto = QString()) { return {true, texto}; }
    static ResultadoComando falha(const QString& texto) { return {false, texto}; }
};

// Um COMANDO é uma função que recebe o PrintFlow e devolve um ResultadoComando.
// ≈ Func<PrintFlow, ResultadoComando> do C# / Function<PrintFlow, ResultadoComando> do Java.
// A janela cria o comando (uma lambda) e quem EXECUTA é a thread Executor.
using AcaoDeComando = std::function<ResultadoComando(PrintFlow&)>;

// O Qt precisa "conhecer" um tipo para conseguir guardá-lo na fila de mensagens de outra thread.
// Q_DECLARE_METATYPE declara; qRegisterMetaType (abaixo) registra em tempo de execução.
Q_DECLARE_METATYPE(SimulacaoPtr)
Q_DECLARE_METATYPE(SimulacaoFraca)
Q_DECLARE_METATYPE(PacotePtr)

// Chamada uma vez, no construtor da PonteNucleo, antes de qualquer mensagem ser enviada.
inline void registrarTiposDaPonte() {
    qRegisterMetaType<SimulacaoPtr>("SimulacaoPtr");
    qRegisterMetaType<SimulacaoFraca>("SimulacaoFraca");
    qRegisterMetaType<PacotePtr>("PacotePtr");
}
