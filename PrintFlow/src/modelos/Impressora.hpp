// =====================================================================================================
// ARQUIVO: Impressora.hpp
//
// O QUE É:
//   Uma impressora simulada. Cada impressora tem a SUA PRÓPRIA THREAD, que dorme até receber um trabalho,
//   "imprime" página por página (cada página leva 1/velocidade segundos simulados) e devolve o trabalho ao
//   Spooler quando termina ou quando é interrompida.
//
// CONCEITOS DE SO:
//   [SO: DISPOSITIVO DE I/O]  lento e não compartilhável: imprime UM trabalho por vez.
//   [SO: THREAD]              uma thread por impressora.
//   [SO: MONITOR]             mutex + variável de condição (cv): a thread da impressora espera "ter
//                             trabalho" e, durante cada página, espera "pediram para interromper".
//                             É o Wait/Signal dos monitores (≈ wait()/notify() do Java, Monitor.Wait/Pulse do C#).
//   [SO: INTERRUPÇÃO]         remover/falhar a impressora acorda a thread NO MEIO da página (analogia com
//                             uma interrupção de hardware: parar, salvar o progresso, tratar o evento).
//   [SO: CHECKPOINT]          uma página só conta quando o tempo dela termina sem interrupção.
// =====================================================================================================
#pragma once

#include <condition_variable>   // std::condition_variable: a "fila de espera" do monitor
#include <functional>           // std::function<void()> ≈ Runnable (Java) / Action (C#)
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "modelos/TrabalhoImpressao.hpp"

class Relogio;
class Spooler;
class Monitoramento;

// [SO: ESTADOS] Estados de uma impressora.
//   DISPONIVEL = livre, pode receber trabalho     IMPRIMINDO = ocupada com um trabalho
//   COM_FALHA  = quebrada, até ser reparada       ENCERRANDO = saindo (removida ou sistema encerrando)
enum class EstadoImpressora { DISPONIVEL, IMPRIMINDO, COM_FALHA, ENCERRANDO };

inline const char* nomeDoEstado(EstadoImpressora estado) {
    switch (estado) {
        case EstadoImpressora::DISPONIVEL: return "DISPONIVEL";
        case EstadoImpressora::IMPRIMINDO: return "IMPRIMINDO";
        case EstadoImpressora::COM_FALHA:  return "COM_FALHA";
        case EstadoImpressora::ENCERRANDO: return "ENCERRANDO";
    }
    return "?";
}

// Fotografia (cópia) do estado da impressora, para telas e métricas.
struct FotoImpressora {
    int id = 0;
    std::string nome;
    double velocidade = 0.0;
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    bool comunicacaoOk = true;
    std::optional<TrabalhoImpressao> trabalho;   // o trabalho atual, se houver (≈ Optional<Trabalho>)
    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double utilizacao = 0.0;                     // fração do tempo de vida em que esteve ocupada (0 a 1)
};

class Impressora {
public:
    // "avisarQueFicouLivre" é uma função (callback) que a impressora chama quando termina um trabalho, para
    // acordar o Escalonador. [C++] std::function<void()> ≈ Runnable (Java) / Action (C#).
    Impressora(int id, std::string nome, double paginasPorSegundo, int idWorker,
               const Relogio& relogio, Spooler& spooler, Monitoramento& monitor,
               std::function<void()> avisarQueFicouLivre);
    ~Impressora();

    // [C++] "= delete" PROÍBE copiar uma impressora (ela tem thread e mutex, que não podem ser copiados).
    //       Em Java/C# isso não é preciso porque "b = a" não copia objetos, só a referência.
    Impressora(const Impressora&) = delete;
    Impressora& operator=(const Impressora&) = delete;

    void iniciar();            // [SO: THREAD] cria a thread da impressora
    void aguardarTermino();    // [SO: JOIN] espera a thread terminar

    // Chamados por OUTRAS threads (Escalonador, Gerenciador, Verificador de saúde):
    void atribuirTrabalho(TrabalhoImpressao trabalho);    // entrega um trabalho e acorda a impressora (notify)
    void solicitarEncerramento(MotivoInterrupcao motivo); // pede para a impressora sair (remoção/encerramento)
    void registrarFalha(MotivoInterrupcao motivo);        // simula falha: interrompe e fica COM_FALHA
    bool reparar();                                       // COM_FALHA -> DISPONIVEL
    void definirComunicacao(bool ok);                     // worker parou/voltou a responder

    bool estaDisponivel() const;
    FotoImpressora foto() const;

    // Getters curtos, escritos direto aqui. Esses campos são "const" (nunca mudam), então podem ser lidos
    // sem trava.
    int id() const { return idImpressora; }
    int idWorker() const { return idDoWorker; }
    const std::string& nome() const { return nomeImpressora; }
    double velocidade() const { return paginasPorSegundo; }

private:
    void executar();                                              // o laço da thread da impressora
    // [C++] Estes métodos recebem a trava (unique_lock) por referência porque precisam soltá-la e
    //       retomá-la no meio (o wait da cv solta a trava enquanto dorme).
    void imprimirPaginas(std::unique_lock<std::mutex>& trava);
    void entregarTrabalho(std::unique_lock<std::mutex>& trava);
    void interromper(MotivoInterrupcao motivo);                   // marca o pedido e acorda a thread

    // Dados fixos (const): não precisam de trava.
    const int idImpressora;
    const std::string nomeImpressora;
    const double paginasPorSegundo;
    const int idDoWorker;
    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;
    const std::function<void()> avisarQueFicouLivre;
    const double criadaEm;

    // [SO: MONITOR] O "monitor" desta impressora = este mutex + esta variável de condição.
    // Todos os campos abaixo (até tempoOcupado) só são lidos/alterados com o mutex travado.
    mutable std::mutex mutex;
    std::condition_variable cv;
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    std::optional<TrabalhoImpressao> trabalhoAtual;               // o trabalho que está imprimindo (ou vazio)
    // [SO: INTERRUPÇÃO] A "linha de interrupção": quando deixa de ser NENHUM, a thread para a página atual.
    MotivoInterrupcao pedidoDeInterrupcao = MotivoInterrupcao::NENHUM;
    bool comunicacaoOk = true;   // false = o worker não responde: as páginas NÃO são confirmadas

    // Estatísticas da impressora.
    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double tempoOcupado = 0.0;
    double inicioDoTrabalhoAtual = 0.0;

    // Trava separada só para o join: a remoção e o encerramento podem tentar fazer join AO MESMO TEMPO, e
    // fazer join duas vezes na mesma thread é erro. Com esta trava, um espera o outro.
    std::mutex mutexDoJoin;
    std::thread thread;
};
