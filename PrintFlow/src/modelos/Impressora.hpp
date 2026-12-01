#pragma once
// =============================================================================
// Impressora — um dispositivo de saída lento e NÃO compartilhável.
//
// Cada impressora tem a SUA thread (exigência do checkpoint). A thread:
//   1. dorme até receber um trabalho do Escalonador (espera condicional);
//   2. "imprime" página por página, esperando 1/velocidade segundos simulados
//      por página (relógio interno, sem impressora de verdade);
//   3. ao terminar, devolve o trabalho ao Spooler como CONCLUIDO;
//   4. se for interrompida no meio, devolve o trabalho com as páginas que
//      faltam (as já impressas não se perdem).
//
// INTERRUPÇÃO: remover a impressora, uma falha simulada ou a queda do worker
// fazem outra thread chamar solicitarEncerramento()/registrarFalha(). Isso
// marca um "pedido de interrupção" e acorda a thread da impressora, que
// estava dormindo no meio de uma página (como um sinal de hardware que tira
// a CPU do que ela estava fazendo).
//
// REGRA DE CONFIRMAÇÃO (checkpoint por página): uma página só conta quando o
// tempo dela termina SEM interrupção e COM comunicação com o worker. A página
// que estava "no meio" quando houve interrupção é impressa de novo depois.
// Por isso a garantia é "pelo menos uma vez" (at-least-once), e não
// "exatamente uma vez".
//
// Concorrência: cada impressora protege seus próprios dados com 'mutex'.
// Os campos marcados como "imutáveis" nunca mudam e podem ser lidos sem trava.
// =============================================================================
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "modelos/TrabalhoImpressao.hpp"

class Relogio;
class Spooler;
class Monitoramento;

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

// Cópia do estado da impressora para a interface/métricas.
struct FotoImpressora {
    int id = 0;
    std::string nome;
    double velocidade = 0.0;
    int idWorker = 0;
    std::string nomeWorker;
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    bool comunicacaoOk = true;
    std::optional<TrabalhoImpressao> trabalho;  // o que está imprimindo agora
    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double utilizacao = 0.0;  // fração do tempo em que esteve ocupada (0..1)
};

// Como a impressora terminou, informado pela própria thread dela.
enum class DesfechoDaSaida {
    SEM_TRABALHO,  // não havia trabalho na impressora quando a saída foi pedida
    CONCLUIDO,     // terminou o trabalho que estava imprimindo
    INTERROMPIDO   // devolveu o trabalho ao Spooler ('motivo' diz por quê)
};

struct ResultadoDaSaida {
    DesfechoDaSaida desfecho = DesfechoDaSaida::SEM_TRABALHO;
    MotivoInterrupcao motivo = MotivoInterrupcao::NENHUM;
};

class Impressora {
public:
    Impressora(int id, std::string nome, double paginasPorSegundo, int idWorker, std::string nomeWorker,
               const Relogio& relogio, Spooler& spooler, Monitoramento& monitor,
               std::function<void()> avisarQueFicouLivre);
    ~Impressora();

    // Uma impressora tem thread e mutex: não pode ser copiada.
    Impressora(const Impressora&) = delete;
    Impressora& operator=(const Impressora&) = delete;

    void iniciar();  // cria a thread
    // join: espera a thread acabar e diz como foi a saída. Só UMA thread pode
    // chamar por vez (quem removeu a impressora OU o encerramento do sistema).
    ResultadoDaSaida aguardarTermino();

    // ----- Comandos vindos de OUTRAS threads ------------------------------
    // Escalonador: entrega um trabalho. Só aceita se estiver DISPONIVEL.
    bool atribuirTrabalho(TrabalhoImpressao& trabalho);
    // Remoção/encerramento. motivo NENHUM = remoção graciosa (termina o
    // trabalho atual antes de sair); outro motivo = interrompe na hora.
    // Se já houver uma interrupção pendente, o PRIMEIRO motivo vale: assim uma
    // falha não deixa de contar porque a impressora foi removida logo depois.
    void solicitarEncerramento(MotivoInterrupcao motivo);
    // Falha simulada (da própria impressora ou do worker): interrompe e fica COM_FALHA.
    void registrarFalha(MotivoInterrupcao motivo);
    // COM_FALHA -> DISPONIVEL.
    bool reparar();
    // O worker parou/voltou a responder. Sem comunicação, páginas não são confirmadas.
    void definirComunicacao(bool ok);

    // ----- Consultas ----------------------------------------------------------
    bool estaDisponivel() const;
    FotoImpressora foto() const;

    int id() const { return idImpressora; }
    const std::string& nome() const { return nomeImpressora; }
    double velocidade() const { return paginasPorSegundo; }

private:
    void executar();  // CORPO DA THREAD (o "driver" da impressora)

    // ----- Imutáveis (lidos sem trava) ----------------------------------------
    const int idImpressora;
    const std::string nomeImpressora;
    const double paginasPorSegundo;
    const int idDoWorker;
    const std::string nomeDoWorker;
    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;
    const std::function<void()> avisarQueFicouLivre;  // acorda o Escalonador
    const double criadaEm;

    // ----- Estado protegido por 'mutex' ----------------------------------------
    mutable std::mutex mutex;
    std::condition_variable cv;  // a thread da impressora dorme aqui
    EstadoImpressora estado = EstadoImpressora::DISPONIVEL;
    std::optional<TrabalhoImpressao> trabalhoAtual;  // vazio = sem trabalho
    MotivoInterrupcao pedidoDeInterrupcao = MotivoInterrupcao::NENHUM;
    bool deveEncerrar = false;
    ResultadoDaSaida resultadoDaSaida;  // gravado pela thread da impressora
    bool comunicacaoOk = true;
    // métricas
    int paginasImpressas = 0;
    int trabalhosConcluidos = 0;
    int interrupcoes = 0;
    double tempoOcupado = 0.0;           // soma dos períodos com trabalho
    double inicioDoTrabalhoAtual = 0.0;

    std::thread thread;
};
