// =====================================================================================================
// ARQUIVO: Spooler.hpp  (declaração da classe Spooler)
//
// O QUE É:
//   O Spooler é o "coração" do PrintFlow. É a FILA DE IMPRESSÃO compartilhada entre quem PRODUZ trabalhos
//   (as threads dos Processos) e quem CONSOME trabalhos (a thread do Escalonador, que entrega cada trabalho
//   para uma impressora).
//
// CONCEITOS DE SO QUE APARECEM AQUI:
//   [SO: SPOOLING]             o processo entrega o arquivo ao spool e segue a vida, sem esperar a impressora.
//   [SO: PRODUTOR-CONSUMIDOR]  Processos produzem trabalhos; o Escalonador consome.
//   [SO: SEMÁFORO]             dois semáforos contadores: "vagas" (o "vazio" do livro) e "trabalhosProntos"
//                              (o "cheio" do livro).
//   [SO: MUTEX]                "mutexFila" protege a região crítica (a fila e as listas).
//   [SO: ATÔMICO]              "encerrando" é lido por várias threads sem trava.
//
// [C++] .hpp x .cpp: em Java/C# a classe é escrita num arquivo só. Em C++ costuma-se separar:
//       o .hpp ("header") DECLARA a classe (campos e assinaturas dos métodos, como uma interface) e o .cpp
//       IMPLEMENTA os métodos. Quem quer usar a classe faz #include do .hpp.
//       Guia rápido de C++ para quem sabe Java/C#: veja o começo de src/main.cpp.
// =====================================================================================================

// [C++] "#pragma once" garante que este arquivo só seja incluído UMA vez por compilação, mesmo que vários
//       arquivos façam #include dele (evita "classe declarada duas vezes"). Não existe equivalente em Java/C#
//       porque lá não há #include.
#pragma once

// [C++] #include ≈ "import" do Java / "using" do C#, mas é mais "bruto": o compilador literalmente copia o
//       conteúdo do arquivo incluído aqui dentro. Os que têm <...> são da biblioteca padrão do C++.
#include <atomic>      // std::atomic          ≈ AtomicBoolean/AtomicInteger (Java) ou Interlocked (C#)
#include <deque>       // std::deque           ≈ ArrayDeque (Java) / fila de duas pontas
#include <mutex>       // std::mutex           ≈ o "cadeado" de synchronized (Java) / lock (C#)
#include <optional>    // std::optional<T>     ≈ Optional<T> (Java) / T? (C#): "um valor ou nada"
#include <semaphore>   // std::counting_semaphore ≈ java.util.concurrent.Semaphore / SemaphoreSlim (C#)
#include <string>      // std::string          ≈ String
#include <vector>      // std::vector<T>       ≈ ArrayList<T> (Java) / List<T> (C#)

// Arquivos do próprio projeto (entre aspas).
#include "modelos/TrabalhoImpressao.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Relogio.hpp"

// -----------------------------------------------------------------------------------------------------
// FotoSpooler: uma "fotografia" (CÓPIA) do estado do spool num instante.
// Quem quer mostrar a fila na tela (CLI ou GUI) pede uma foto em vez de mexer na fila de verdade. Assim a
// tela nunca segura a trava da fila por muito tempo e nunca vê a fila "pela metade".
//
// [C++] "struct" em C++ é igual a "class", só que os membros são públicos por padrão. Usamos struct para
//       "pacotes de dados" simples (como um record do Java / C#).
// -----------------------------------------------------------------------------------------------------
struct FotoSpooler {
    std::vector<TrabalhoImpressao> fila;        // trabalhos esperando (estado PRONTO), na ordem da fila
    std::vector<TrabalhoImpressao> concluidos;  // trabalhos que terminaram
    std::vector<TrabalhoImpressao> dlq;         // "Dead Letter Queue": trabalhos que falharam demais
    int capacidade = 0;                         // quantos trabalhos cabem no spool
    int ocupacao = 0;                           // quantos ocupam vaga agora (na fila + imprimindo)
    int picoDaFila = 0;                         // maior tamanho que a fila já teve
    int picoDeOcupacao = 0;                     // maior ocupação que o spool já teve
};

// -----------------------------------------------------------------------------------------------------
// A classe Spooler.
// -----------------------------------------------------------------------------------------------------
class Spooler {
// [C++] Em vez de escrever "public" na frente de cada método (Java/C#), o C++ usa "seções":
//       tudo abaixo de "public:" é público até aparecer "private:".
public:
    // Construtor. [C++] "const Configuracao& config" = recebe uma REFERÊNCIA somente-leitura (não copia o
    // objeto). "Monitoramento& monitor" = referência que pode ser modificada. Em Java/C# objetos já são
    // passados por referência; em C++ é preciso pedir isso com "&", senão o objeto inteiro é COPIADO.
    Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor);

    // [SO: PRODUTOR-CONSUMIDOR] Lado do PRODUTOR. Chamado pela thread de um Processo.
    // Faz DOWN(vagas) e, se o spool estiver cheio, a thread do processo BLOQUEIA até abrir vaga (ou desistir).
    // Devolve o id do trabalho criado, ou "nada" (std::nullopt) se foi rejeitado.
    std::optional<int> enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                      const std::string& nomeArquivo, int paginas);

    // [SO: PRODUTOR-CONSUMIDOR] Lado do CONSUMIDOR. Chamado pela thread do Escalonador.
    // Faz DOWN(trabalhosProntos): se a fila estiver vazia, o Escalonador DORME aqui até chegar trabalho.
    // Devolve false quando o sistema está encerrando (sinal para o Escalonador terminar).
    bool aguardarTrabalhoPronto();

    // Tira o próximo trabalho da fila (dentro da região crítica) e o marca como IMPRIMINDO.
    // [SO: ESCALONAMENTO] A política (FIFO ou SJF) decide QUAL trabalho sai.
    TrabalhoImpressao retirarProximoTrabalho(PoliticaEscalonamento politica, const std::string& nomeImpressora);

    // Chamados pela thread da IMPRESSORA quando o trabalho termina ou é interrompido.
    void concluirTrabalho(TrabalhoImpressao trabalho);                         // terminou: UP(vagas)
    void devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo); // interrompido: volta à fila
    // Reenvio manual de um trabalho que estava na DLQ. "std::string& erro" é um parâmetro de SAÍDA
    // (≈ "out string erro" do C#): se der errado, o método escreve o motivo nele.
    bool reenviarDaDLQ(int idTrabalho, std::string& erro);

    void encerrar();          // faz o "corte": depois disso nenhum trabalho novo entra
    // [C++] "const" no fim do método = este método NÃO altera o objeto (só lê). Não existe em Java/C#.
    FotoSpooler foto() const;

private:
    bool esperarVaga();                                   // espera por vaga em "fatias" de 50 ms
    void inserirNaFila(TrabalhoImpressao trabalho);       // insere mantendo a ordem de chegada (por id)
    void enviarParaDLQ(TrabalhoImpressao trabalho, MotivoInterrupcao motivo);
    void sairDoSpool(TrabalhoImpressao trabalho, std::vector<TrabalhoImpressao>& destino,
                     TipoEvento evento, const std::string& mensagem);

    // Referências para objetos que PERTENCEM a outra classe (o PrintFlow). O Spooler só os usa.
    const Configuracao& config;
    const Relogio& relogio;
    Monitoramento& monitor;

    // [SO: SEMÁFORO] Os dois semáforos contadores do produtor-consumidor clássico:
    //   vagas            = quantas vagas livres o spool tem. Começa em "capacidade" (o "vazio" do livro).
    //                      DOWN quando um trabalho entra; UP quando um trabalho SAI do spool (conclui ou DLQ).
    //   trabalhosProntos = quantos trabalhos estão esperando na fila. Começa em 0 (o "cheio" do livro).
    //                      UP quando um trabalho entra na fila; DOWN quando o Escalonador vai retirar um.
    // [C++] acquire() = DOWN/P/wait   |   release() = UP/V/signal   (≈ Semaphore.acquire()/release() do Java)
    std::counting_semaphore<> vagas;
    std::counting_semaphore<> trabalhosProntos;

    // [SO: MUTEX] O cadeado da região crítica. Tudo o que está abaixo (fila, listas, contadores) só é lido
    // ou alterado com este mutex travado. ≈ o objeto usado em "synchronized(obj)" (Java) / "lock(obj)" (C#).
    // [C++] "mutable" permite travar o mutex até dentro de métodos "const" (como foto()), que só leem.
    mutable std::mutex mutexFila;
    std::deque<TrabalhoImpressao> fila;          // a FILA do spool (trabalhos PRONTO)
    std::vector<TrabalhoImpressao> concluidos;   // histórico dos concluídos
    std::vector<TrabalhoImpressao> dlq;          // trabalhos que estouraram o limite de falhas
    int proximoId = 1;                           // gerador de ids (J1, J2, ...)
    int ocupacao = 0;                            // trabalhos dentro do spool (fila + imprimindo)
    int picoDaFila = 0;
    int picoDeOcupacao = 0;
    // [SO: ATÔMICO] Lido por várias threads SEM trava, por isso é atômico (leitura/escrita indivisível).
    // Só MUDA com mutexFila travado (esse instante é o "corte" do encerramento).
    std::atomic<bool> encerrando{false};
};
