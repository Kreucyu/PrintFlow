// =====================================================================================================
// ARQUIVO: GerenciadorImpressoras.hpp
//
// O QUE É:
//   O "registro" de workers e impressoras: adiciona, remove, simula falhas, repara, e responde à pergunta
//   do Escalonador "quais impressoras estão livres?" (esperando, se nenhuma estiver).
//
// CONCEITOS DE SO:
//   [SO: MUTEX]   mutexRegistro protege a lista de workers e impressoras.
//   [SO: MONITOR] cvImpressoraLivre: o Escalonador DORME nela até existir impressora livre
//                 (Wait); quem libera/adiciona/repara impressora faz notify (Signal).
//   [SO: JOIN]    remover impressora = pedir para a thread dela sair e esperar (join) FORA da trava.
// =====================================================================================================
#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "modelos/Worker.hpp"

class Relogio;
class Spooler;
class Monitoramento;

// Resposta de aguardarImpressorasLivres(): a lista de impressoras livres JUNTO com a trava do registro
// ainda travada. Enquanto quem recebeu este objeto o mantiver, ninguém consegue remover essas impressoras
// (então os ponteiros da lista continuam válidos). Quando o objeto é destruído, a trava é solta (RAII).
// [C++] "Impressora*" = ponteiro "cru" (só o endereço, sem contagem). Seguro aqui SÓ porque a trava garante
//       que as impressoras não somem enquanto a lista é usada.
struct ImpressorasLivres {
    std::unique_lock<std::mutex> trava;
    std::vector<Impressora*> lista;
};

// Resultado de um heartbeat de um worker (para o VerificadorDeSaude decidir o próximo estado).
struct SaudeDoWorker {
    int id = 0;
    EstadoWorker estado = EstadoWorker::ONLINE;
    double atraso = 0.0;   // há quanto tempo (simulado) não manda heartbeat
};

class GerenciadorImpressoras {
public:
    GerenciadorImpressoras(const Relogio& relogio, Spooler& spooler, Monitoramento& monitor);
    ~GerenciadorImpressoras();

    // Workers. Os métodos "int" devolvem o id criado (0 = não criou); os "bool" dizem se deu certo.
    int adicionarWorker(const std::string& nome);
    bool removerWorker(int idWorker);
    bool simularFalhaDoWorker(int idWorker);   // o worker para de mandar heartbeat e de confirmar páginas
    bool recuperarWorker(int idWorker);        // volta a responder

    // Impressoras.
    int adicionarImpressora(const std::string& nome, double velocidade, int idWorker);
    bool removerImpressora(int idImpressora, bool graciosa);   // graciosa = espera o trabalho atual terminar
    bool falharImpressora(int idImpressora);
    bool repararImpressora(int idImpressora);

    // [SO: MONITOR] Usado pelo Escalonador: dorme até existir impressora livre (ou o sistema encerrar).
    ImpressorasLivres aguardarImpressorasLivres();

    // Usados pela thread do VerificadorDeSaude.
    std::vector<SaudeDoWorker> coletarHeartbeats();
    void mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado, const std::string& motivo);

    std::vector<FotoWorker> foto() const;
    void encerrar();   // encerra TODAS as impressoras e faz join de todas

private:
    int criarWorker(const std::string& nome);
    Worker* buscarWorker(int idWorker);                        // devolve nullptr (≈ null) se não achar
    std::shared_ptr<Impressora> buscarImpressora(int idImpressora);
    std::vector<Impressora*> listarLivres() const;
    void avisarQueImpressoraFicouLivre();                      // callback chamado pelas impressoras
    void esperarSaida(const std::vector<std::shared_ptr<Impressora>>& impressoras);

    const Relogio& relogio;
    Spooler& spooler;
    Monitoramento& monitor;

    // [SO: MUTEX] + [SO: MONITOR]: a trava do registro e a "fila de espera" do Escalonador.
    mutable std::mutex mutexRegistro;
    std::condition_variable cvImpressoraLivre;
    std::vector<Worker> workers;                       // workers e suas impressoras
    std::vector<std::shared_ptr<Impressora>> saindo;   // impressoras removidas cuja thread ainda não terminou
    int proximoIdWorker = 1;
    int proximoIdImpressora = 1;
    bool encerrando = false;
};
