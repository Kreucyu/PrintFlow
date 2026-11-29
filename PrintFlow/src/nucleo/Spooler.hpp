#pragma once
// =============================================================================
// Spooler — o núcleo do PrintFlow: a FILA ÚNICA de trabalhos.
//
// Por que existe? A impressora é lenta e não pode ser usada por dois processos
// ao mesmo tempo. Em vez de cada processo esperar a impressora, ele entrega o
// trabalho ao spool e continua rodando. O spool guarda os trabalhos em ordem
// de chegada até alguma impressora poder atendê-los.
//
// Papel no modelo cliente-servidor: os PROCESSOS são clientes; o Spooler é o
// servidor que recebe os pedidos. Os processos não conhecem as impressoras.
//
// ------------------------- PRODUTOR-CONSUMIDOR -------------------------------
//   Produtores : threads de Processo (enviarTrabalho)
//   Consumidor : thread do Escalonador (aguardarTrabalhoPronto + retirar...)
//   Buffer     : 'fila' (std::deque), com capacidade limitada
//
//   Semáforo 'vagas'            (valor inicial = capacidadeDoSpool)
//       DOWN: enviarTrabalho()    -> o produtor reserva um lugar no spool
//       UP  : concluirTrabalho()  -> o trabalho saiu do spool (ou foi p/ DLQ)
//       Quem bloqueia: o PROCESSO, quando o spool está cheio (backpressure)
//
//   Semáforo 'trabalhosProntos' (valor inicial = 0)
//       UP  : enviarTrabalho() / devolverTrabalho() -> há trabalho novo na fila
//       DOWN: aguardarTrabalhoPronto()               -> o escalonador consome
//       Quem bloqueia: o ESCALONADOR, quando a fila está vazia
//
//   Mutex 'mutexFila': exclusão mútua na REGIÃO CRÍTICA (inserir/retirar da
//   fila, mover para concluídos/DLQ). Os semáforos CONTAM; o mutex PROTEGE.
//
// Por que a vaga pertence ao trabalho até ele SAIR do spool (e não só enquanto
// está na fila)? Se a vaga fosse devolvida ao sair da fila, um trabalho
// interrompido poderia não ter lugar para voltar: ou ele se perderia (proibido)
// ou a thread que remove a impressora ficaria bloqueada esperando vaga (risco
// de deadlock). Assim, a volta para a fila nunca precisa esperar.
// =============================================================================
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <semaphore>
#include <string>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Relogio.hpp"

class Monitoramento;

// Cópia do estado do spool para a interface (ninguém mexe na fila real).
struct FotoSpooler {
    std::vector<TrabalhoImpressao> fila;        // PRONTO, mais antigo primeiro
    std::vector<TrabalhoImpressao> concluidos;  // na ordem em que terminaram
    std::vector<TrabalhoImpressao> dlq;         // Dead Letter Queue
    int capacidade = 0;
    int ocupacao = 0;        // trabalhos dentro do spool (fila + imprimindo)
    int picoDaFila = 0;
    int picoDeOcupacao = 0;
};

class Spooler {
public:
    Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor);

    // ----- PRODUTORES (threads de Processo) ---------------------------------
    // Coloca um trabalho na fila. Devolve o id do trabalho, ou nada (nullopt)
    // se ele foi rejeitado por falta de vaga ou porque o sistema está fechando.
    std::optional<int> enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                      const std::string& nomeArquivo, int paginas);

    // ----- CONSUMIDOR (thread do Escalonador) --------------------------------
    // DOWN(trabalhosProntos): dorme até existir trabalho. false = encerrando.
    bool aguardarTrabalhoPronto();
    // Tira da fila o trabalho escolhido pela política (FIFO => o da frente).
    std::optional<TrabalhoImpressao> retirarProximoTrabalho(PoliticaEscalonamento politica,
                                                            const std::string& nomeImpressora);

    // ----- IMPRESSORAS (threads de Impressora) -------------------------------
    void concluirTrabalho(TrabalhoImpressao trabalho);
    // Trabalho interrompido volta para a fila com as páginas que faltam
    // (ou vai para a DLQ se passou do limite de falhas).
    void devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo);

    // ----- DLQ (interface) ----------------------------------------------------
    bool reenviarDaDLQ(int idTrabalho, std::string& erro);

    // ----- Utilidades ----------------------------------------------------------
    // Espera (sem busy waiting) até 'quantidade' trabalhos estarem concluídos.
    bool aguardarConcluidos(size_t quantidade, double limiteSimulado);
    void encerrar();
    FotoSpooler foto() const;

private:
    // Insere mantendo a fila ordenada pelo id (= ordem de chegada).
    // Exige que 'mutexFila' já esteja travado por quem chama.
    void inserirNaOrdemDeChegada(TrabalhoImpressao trabalho);

    const Configuracao& config;
    const Relogio& relogio;
    Monitoramento& monitor;

    // Semáforos do produtor-consumidor (veja o cabeçalho deste arquivo).
    std::counting_semaphore<> vagas;
    std::counting_semaphore<> trabalhosProntos;

    // Tudo abaixo é protegido por 'mutexFila'.
    mutable std::mutex mutexFila;
    std::condition_variable cvConclusao;   // avisa quem espera conclusões
    std::deque<TrabalhoImpressao> fila;
    std::vector<TrabalhoImpressao> concluidos;
    std::vector<TrabalhoImpressao> dlq;
    int proximoId = 1;
    int ocupacao = 0;
    int picoDaFila = 0;
    int picoDeOcupacao = 0;

    // Encerramento: flags atômicas porque são lidas fora do mutex.
    std::atomic<bool> encerrando{false};
    std::atomic<int> produtoresAguardandoVaga{0};
};
