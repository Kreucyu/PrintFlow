#pragma once
// =============================================================================
// GerenciadorImpressoras — o REGISTRO de workers e impressoras.
//
// Responsabilidades:
//   - adicionar/remover workers e impressoras com a simulação rodando;
//   - criar e encerrar com segurança as threads das impressoras;
//   - simular falhas (de impressora e de worker) e recuperações;
//   - mostrar ao Escalonador quais impressoras estão livres;
//   - aplicar as mudanças de estado dos workers decididas pelo VerificadorDeSaude.
//
// Por que workers e impressoras ficam na MESMA classe? Toda impressora pertence
// a um worker. Separar em dois gerenciadores exigiria duas travas que sempre
// teriam de ser usadas juntas (mais risco de deadlock, mais coisa para estudar).
//
// ------------------------------ SINCRONIZAÇÃO --------------------------------
// 'mutexRegistro' protege a lista de workers, as impressoras de cada worker e
// os estados dos workers.
//
// 'cvImpressoraLivre' é onde o Escalonador DORME esperando uma impressora livre.
// Quem acorda o Escalonador (notify):
//   impressora terminou trabalho, impressora adicionada, impressora reparada,
//   worker voltou a ONLINE, encerramento.
//
// ORDEM DAS TRAVAS (prevenção de deadlock — sempre nesta ordem, nunca ao contrário):
//   1º mutexRegistro  ->  2º mutex de uma Impressora OU mutexFila do Spooler
//   O Monitoramento é "folha": pode ser chamado com qualquer trava, porque ele
//   nunca chama ninguém de volta.
//
// CICLO DE VIDA DAS THREADS DAS IMPRESSORAS:
//   adicionar: cria o objeto, chama iniciar() (cria a thread) e registra.
//   remover:   (1) com a trava: tira da lista e pede o encerramento;
//              (2) SEM a trava: join (espera a thread terminar);
//              (3) só então o objeto é destruído.
//   O passo (2) precisa ser fora da trava: a thread da impressora pode
//   precisar do mutexRegistro para terminar (avisarQueImpressoraFicouLivre).
//   Esperar por ela segurando a trava poderia causar deadlock e, numa remoção
//   graciosa, pararia o sistema inteiro até o trabalho atual acabar.
//
// REMOÇÃO x ENCERRAMENTO DO SISTEMA:
//   Uma impressora em remoção já saiu da lista, mas a thread dela ainda vive.
//   'remocoesEmAndamento' conta essas remoções: encerrarImpressoras() interrompe
//   as graciosas (o trabalho volta à fila com o progresso) e só retorna quando
//   todas terminarem. O join continua sendo feito por QUEM PEDIU a remoção:
//   cada thread de impressora tem exatamente um responsável pelo join.
// =============================================================================
#include <condition_variable>
#include <mutex>
#include <string>
#include <vector>

#include "modelos/Worker.hpp"

class Relogio;
class Spooler;
class Monitoramento;

// Informações que o VerificadorDeSaude precisa para decidir o estado.
struct SaudeDoWorker {
    int id = 0;
    std::string nome;
    EstadoWorker estado = EstadoWorker::ONLINE;
    double ultimoHeartbeat = 0.0;
    bool falhaSimulada = false;
};

class GerenciadorImpressoras {
public:
    GerenciadorImpressoras(const Relogio& relogio, Spooler& spooler, Monitoramento& monitor);
    ~GerenciadorImpressoras();

    // ----- Workers -----------------------------------------------------------
    int adicionarWorker(const std::string& nome);   // devolve o id (0 = erro)
    bool removerWorker(int idWorker);
    bool simularFalhaDoWorker(int idWorker);        // "a máquina caiu"
    bool recuperarWorker(int idWorker);             // "a máquina voltou"
    // Id do primeiro worker; se não houver nenhum, cria "worker-1" (0 = erro).
    // Procurar e criar acontecem na mesma região crítica: duas chamadas ao
    // mesmo tempo não criam dois workers.
    int primeiroWorkerOuNovo();

    // ----- Impressoras ---------------------------------------------------------
    int adicionarImpressora(const std::string& nome, double velocidade, int idWorker);
    bool removerImpressora(int idImpressora, bool graciosa);
    bool falharImpressora(int idImpressora);
    bool repararImpressora(int idImpressora);

    // ----- Usado SOMENTE pelo Escalonador ----------------------------------------
    // Dorme até existir impressora livre em um worker ONLINE (ou até o
    // encerramento). Devolve a trava do registro AINDA FECHADA: o Escalonador
    // escolhe e entrega o trabalho dentro da MESMA região crítica, então
    // nenhuma impressora pode ser removida no meio da decisão.
    std::unique_lock<std::mutex> aguardarImpressoraLivre();
    // Exige a trava devolvida acima (o parâmetro serve de "comprovante").
    // Lista vazia => o sistema está encerrando.
    std::vector<Impressora*> impressorasLivres(const std::unique_lock<std::mutex>& travaDoRegistro);

    // ----- Usado SOMENTE pelo VerificadorDeSaude ----------------------------------
    std::vector<SaudeDoWorker> lerSaudeDosWorkers() const;
    void registrarHeartbeat(int idWorker, double instante);
    void mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado, const std::string& motivo);

    // ----- Consultas e encerramento -------------------------------------------------
    std::vector<FotoWorker> foto() const;
    void pararDespacho();        // acorda o Escalonador para ele terminar
    // Interrompe todas as impressoras, faz join das que estão na lista e espera
    // as remoções em andamento. Ao retornar, nenhuma thread de impressora vive.
    void encerrarImpressoras();

private:
    class RemocaoEmAndamento;  // RAII: conta uma remoção (ver o .cpp)

    // Chamado pela THREAD DA IMPRESSORA quando ela fica livre.
    void avisarQueImpressoraFicouLivre();

    // Funções auxiliares: todas EXIGEM 'mutexRegistro' travado por quem chama.
    int criarWorker(const std::string& nome);
    Worker* buscarWorker(int idWorker);
    Impressora* buscarImpressora(int idImpressora);
    std::vector<Impressora*> listarLivres() const;

    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;

    mutable std::mutex mutexRegistro;            // protege tudo abaixo
    std::condition_variable cvImpressoraLivre;   // o Escalonador espera aqui
    std::vector<Worker> workers;
    int proximoIdWorker = 1;
    int proximoIdImpressora = 1;
    bool despachoParado = false;
    bool impressorasEncerradas = false;

    std::condition_variable cvRemocoes;  // encerrarImpressoras() espera aqui
    int remocoesEmAndamento = 0;
    // Impressoras em remoção graciosa. Cada ponteiro sai daqui antes de o objeto
    // ser destruído, então enquanto está na lista ele é válido.
    std::vector<Impressora*> emRemocaoGraciosa;
};
