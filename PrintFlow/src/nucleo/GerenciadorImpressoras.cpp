// =====================================================================================================
// ARQUIVO: GerenciadorImpressoras.cpp
//
// Regras importantes deste arquivo:
//   1. Toda mudança na lista de workers/impressoras é feita com mutexRegistro travado ([SO: MUTEX]).
//   2. NUNCA esperamos uma thread (join) segurando mutexRegistro ([SO: DEADLOCK]): a thread que está
//      saindo pode precisar dessa trava para terminar (ela chama avisarQueImpressoraFicouLivre).
//   3. Sempre que uma impressora PODE ter ficado livre, fazemos notify em cvImpressoraLivre ([SO: MONITOR]),
//      para acordar o Escalonador.
// =====================================================================================================
#include "nucleo/GerenciadorImpressoras.hpp"

#include <utility>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"
#include "nucleo/Validacao.hpp"

GerenciadorImpressoras::GerenciadorImpressoras(const Relogio& relogio, Spooler& spooler,
                                               Monitoramento& monitor)
    : relogio(relogio), spooler(spooler), monitor(monitor) {}

// Destrutor: encerra e espera todas as impressoras.
GerenciadorImpressoras::~GerenciadorImpressoras() {
    encerrar();
}

int GerenciadorImpressoras::adicionarWorker(const std::string& nome) {
    // [SO: MUTEX] Região crítica: mexe na lista de workers.
    std::lock_guard<std::mutex> trava(mutexRegistro);
    // Recusa se estiver encerrando ou se o nome for inválido (validarTexto devolve "" quando está tudo certo).
    if (encerrando || !validarTexto("nome do worker", nome).empty()) return 0;
    return criarWorker(nome);
}

// Cria o worker. Chamado com mutexRegistro JÁ travado.
int GerenciadorImpressoras::criarWorker(const std::string& nome) {
    Worker worker;
    worker.id = proximoIdWorker++;
    worker.nome = nome.empty() ? "worker-" + std::to_string(worker.id) : nome;
    worker.ultimoHeartbeat = relogio.agora();
    workers.push_back(worker);   // [C++] guarda uma CÓPIA do worker dentro do vector
    monitor.registrar(TipoEvento::WORKER_ADICIONADO, worker.nome,
                      "worker #" + std::to_string(worker.id) + " adicionado (ONLINE)");
    return worker.id;
}

// -----------------------------------------------------------------------------------------------------
// removerWorker: remove o worker e TODAS as impressoras dele.
// Padrão em duas fases: (1) com a trava, tira da lista e pede para as threads saírem;
//                       (2) sem a trava, espera as threads terminarem (join).
// -----------------------------------------------------------------------------------------------------
bool GerenciadorImpressoras::removerWorker(int idWorker) {
    std::string nome;
    std::vector<std::shared_ptr<Impressora>> impressoras;
    {
        // Fase 1 [SO: MUTEX]
        std::lock_guard<std::mutex> trava(mutexRegistro);
        Worker* worker = buscarWorker(idWorker);
        if (encerrando || worker == nullptr) return false;

        nome = worker->nome;
        impressoras = worker->impressoras;   // cópia dos shared_ptr: as impressoras continuam vivas conosco
        // [C++] std::erase_if(lista, condição) ≈ list.removeIf(...) (Java) / RemoveAll(...) (C#).
        std::erase_if(workers, [&](const Worker& w) { return w.id == idWorker; });

        for (const auto& impressora : impressoras) {
            saindo.push_back(impressora);   // fica na lista "saindo" até o join terminar
            // Remoção imediata: o trabalho em andamento é interrompido e volta para a fila.
            impressora->solicitarEncerramento(MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
        }
    }

    // Fase 2 [SO: JOIN] fora da trava (regra 2 do topo do arquivo).
    esperarSaida(impressoras);
    monitor.registrar(TipoEvento::WORKER_REMOVIDO, nome,
                      "worker removido com " + std::to_string(impressoras.size()) +
                          " impressora(s); trabalhos em andamento voltaram para a fila");
    return true;
}

// [SO: TOLERÂNCIA A FALHAS] Simula a falha do worker: ele para de responder. Não muda o estado na hora:
// quem percebe é o VerificadorDeSaude, pelo atraso do heartbeat (detecção por timeout, como na vida real).
bool GerenciadorImpressoras::simularFalhaDoWorker(int idWorker) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->falhaSimulada) return false;

    worker->falhaSimulada = true;
    // As impressoras dele perdem a comunicação: continuam "imprimindo", mas nenhuma página é confirmada.
    for (const auto& impressora : worker->impressoras) impressora->definirComunicacao(false);
    // Também as que estão saindo (remoção em andamento) e pertenciam a ele.
    for (const auto& impressora : saindo) {
        if (impressora->idWorker() == idWorker) impressora->definirComunicacao(false);
    }
    monitor.registrar(TipoEvento::WORKER_FALHA_SIMULADA, worker->nome,
                      "worker parou de responder (falha simulada): sem heartbeat e sem confirmação de páginas");
    return true;
}

// O worker volta a responder. Ele NÃO vira ONLINE na hora: o verificador o leva a RECOVERING e só depois
// de alguns heartbeats seguidos a ONLINE.
bool GerenciadorImpressoras::recuperarWorker(int idWorker) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || !worker->falhaSimulada) return false;

    worker->falhaSimulada = false;
    for (const auto& impressora : worker->impressoras) impressora->definirComunicacao(true);
    monitor.registrar(TipoEvento::WORKER_VOLTOU_A_RESPONDER, worker->nome,
                      "worker voltou a responder; o verificador de saúde decide quando ele volta a ONLINE");
    return true;
}

// -----------------------------------------------------------------------------------------------------
// adicionarImpressora: cria a impressora, inicia a thread dela e avisa o Escalonador.
// -----------------------------------------------------------------------------------------------------
int GerenciadorImpressoras::adicionarImpressora(const std::string& nome, double velocidade, int idWorker) {
    // Valida antes de travar (validação não mexe em nada compartilhado).
    if (!validarVelocidade(velocidade).empty() || !validarTexto("nome da impressora", nome).empty()) return 0;

    std::lock_guard<std::mutex> trava(mutexRegistro);
    if (encerrando) return 0;
    // idWorker 0 = "tanto faz": usa o primeiro worker (ou cria um, se não houver nenhum).
    if (idWorker == 0) idWorker = workers.empty() ? criarWorker("") : workers.front().id;
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr) return 0;

    const int id = proximoIdImpressora++;
    const std::string nomeFinal = nome.empty() ? "Imp" + std::to_string(id) : nome;
    // [C++] std::make_shared<Impressora>(...) ≈ "new Impressora(...)" guardado num shared_ptr.
    //       O último argumento é uma lambda: o callback que a impressora chama quando fica livre.
    //       "[this]" = a lambda guarda o ponteiro para este gerenciador para poder chamar o método dele.
    auto impressora = std::make_shared<Impressora>(id, nomeFinal, velocidade, worker->id, relogio, spooler,
                                                   monitor, [this] { avisarQueImpressoraFicouLivre(); });
    impressora->definirComunicacao(!worker->falhaSimulada);
    impressora->iniciar();                       // [SO: THREAD] nasce a thread da impressora
    worker->impressoras.push_back(impressora);

    monitor.registrar(TipoEvento::IMPRESSORA_ADICIONADA, "Impressora " + nomeFinal,
                      "#" + std::to_string(id) + ", " + decimal(velocidade) + " pág/s, no " +
                          worker->nome + "; entra DISPONIVEL");
    // [SO: MONITOR] Signal para TODOS que esperam: há uma impressora livre nova (acorda o Escalonador).
    // ≈ notifyAll() (Java) / Monitor.PulseAll (C#).
    cvImpressoraLivre.notify_all();
    return id;
}

// -----------------------------------------------------------------------------------------------------
// removerImpressora: mesma ideia de duas fases do removerWorker.
//   graciosa = true  -> deixa terminar o trabalho atual (quem chamou espera, pode demorar)
//   graciosa = false -> interrompe agora; o trabalho volta para a fila com as páginas que faltam
// -----------------------------------------------------------------------------------------------------
bool GerenciadorImpressoras::removerImpressora(int idImpressora, bool graciosa) {
    std::shared_ptr<Impressora> impressora;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        impressora = buscarImpressora(idImpressora);
        if (encerrando || impressora == nullptr) return false;

        // Tira a impressora do worker: a partir daqui o Escalonador nunca mais a vê.
        // [C++] std::erase(lista, valor) ≈ list.remove(valor).
        for (Worker& worker : workers) std::erase(worker.impressoras, impressora);
        saindo.push_back(impressora);
        impressora->solicitarEncerramento(graciosa ? MotivoInterrupcao::NENHUM
                                                   : MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
    }

    // [SO: JOIN] Espera a thread terminar FORA da trava. Na remoção graciosa isso pode levar o tempo do
    // trabalho atual. (Na GUI, quem espera aqui é a thread Executor, então a tela não trava.)
    esperarSaida({impressora});
    monitor.registrar(TipoEvento::IMPRESSORA_REMOVIDA, "Impressora " + impressora->nome(),
                      graciosa ? "removida (graciosa)" : "removida (imediata)");
    return true;
}

// [SO: JOIN] Espera cada impressora terminar e, depois, tira da lista "saindo" (com a trava, rapidinho).
void GerenciadorImpressoras::esperarSaida(const std::vector<std::shared_ptr<Impressora>>& impressoras) {
    for (const auto& impressora : impressoras) {
        impressora->aguardarTermino();          // join SEM a trava do registro
        std::lock_guard<std::mutex> trava(mutexRegistro);
        std::erase(saindo, impressora);
    }
}

// [SO: TOLERÂNCIA A FALHAS] Falha simulada numa impressora (ex.: papel atolado).
bool GerenciadorImpressoras::falharImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const auto impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_COM_FALHA, "Impressora " + impressora->nome(),
                      "falha simulada (ex.: papel atolado): interrompe o trabalho atual e fica COM_FALHA");
    // Ordem das travas: registro -> impressora (a mesma do resto do sistema).
    impressora->registrarFalha(MotivoInterrupcao::FALHA_DA_IMPRESSORA);
    return true;
}

bool GerenciadorImpressoras::repararImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const auto impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr || !impressora->reparar()) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_REPARADA, "Impressora " + impressora->nome(),
                      "reparada: volta a DISPONIVEL");
    // [SO: MONITOR] A impressora reparada está livre: acorda o Escalonador.
    cvImpressoraLivre.notify_all();
    return true;
}

// -----------------------------------------------------------------------------------------------------
// aguardarImpressorasLivres: chamado pela thread do ESCALONADOR.
// -----------------------------------------------------------------------------------------------------
ImpressorasLivres GerenciadorImpressoras::aguardarImpressorasLivres() {
    // Trava o registro (a trava vai DENTRO do objeto de resposta e só é solta quando ele for destruído).
    ImpressorasLivres livres{std::unique_lock<std::mutex>(mutexRegistro), {}};
    // [SO: MONITOR] Wait com condição: dorme até existir impressora livre OU o sistema encerrar.
    // Enquanto dorme, a trava fica solta (outras threads podem adicionar/liberar impressoras).
    // A cada despertar, a lambda recalcula a lista de livres e confere a condição.
    cvImpressoraLivre.wait(livres.trava, [&] {
        livres.lista = listarLivres();
        return encerrando || !livres.lista.empty();
    });
    // Volta com a trava TRAVADA e a lista preenchida (ou vazia, se estiver encerrando).
    return livres;
}

// Lista as impressoras livres: só as de workers ONLINE e que estejam DISPONIVEL e sem trabalho.
// Chamado com mutexRegistro travado. (Workers DEGRADED/RECOVERING/OFFLINE não recebem trabalho novo.)
std::vector<Impressora*> GerenciadorImpressoras::listarLivres() const {
    std::vector<Impressora*> livres;
    if (encerrando) return livres;
    for (const Worker& worker : workers) {
        if (worker.estado != EstadoWorker::ONLINE) continue;
        for (const auto& impressora : worker.impressoras) {
            // [C++] impressora.get() = o ponteiro "cru" guardado dentro do shared_ptr.
            if (impressora->estaDisponivel()) livres.push_back(impressora.get());
        }
    }
    return livres;
}

// [SO: MONITOR] Chamado pela thread de uma IMPRESSORA quando ela termina um trabalho.
// Por que travar o mutex só para dar notify? Para evitar o "AVISO PERDIDO" (lost wakeup):
//   1. o Escalonador confere "há impressora livre?" -> não;
//   2. ANTES de ele dormir, a impressora fica livre e dá notify (ninguém está dormindo ainda: aviso perdido);
//   3. o Escalonador dorme e ninguém mais o acorda.
// Como o Escalonador segura esta trava desde a conferência até dormir (o wait solta a trava de forma
// atômica), travar aqui garante que o notify só acontece quando ele já está dormindo (ou ainda nem conferiu).
void GerenciadorImpressoras::avisarQueImpressoraFicouLivre() {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    cvImpressoraLivre.notify_all();
}

// -----------------------------------------------------------------------------------------------------
// coletarHeartbeats: chamado pela thread do VERIFICADOR DE SAÚDE a cada intervalo.
// Simula o recebimento dos heartbeats: quem não está com falha simulada "respondeu agora".
// -----------------------------------------------------------------------------------------------------
std::vector<SaudeDoWorker> GerenciadorImpressoras::coletarHeartbeats() {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const double agora = relogio.agora();
    std::vector<SaudeDoWorker> saude;
    for (Worker& worker : workers) {
        if (!worker.falhaSimulada) worker.ultimoHeartbeat = agora;
        // Atraso = há quanto tempo não chega heartbeat (cresce enquanto a falha simulada durar).
        saude.push_back({worker.id, worker.estado, agora - worker.ultimoHeartbeat});
    }
    return saude;
}

// -----------------------------------------------------------------------------------------------------
// mudarEstadoDoWorker: aplica a transição decidida pelo VerificadorDeSaude e suas consequências.
// -----------------------------------------------------------------------------------------------------
void GerenciadorImpressoras::mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado,
                                                 const std::string& motivo) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->estado == novoEstado) return;

    // Troca o estado e guarda o anterior (std::exchange devolve o valor antigo).
    const EstadoWorker anterior = std::exchange(worker->estado, novoEstado);
    const std::string transicao =
        std::string(nomeDoEstado(anterior)) + " -> " + nomeDoEstado(novoEstado) + " (" + motivo + ")";

    switch (novoEstado) {
        case EstadoWorker::DEGRADED:
            // Só deixa de receber trabalho novo (listarLivres ignora workers que não estão ONLINE).
            monitor.registrar(TipoEvento::WORKER_DEGRADADO, worker->nome,
                              transicao + "; não recebe trabalhos novos");
            break;

        case EstadoWorker::OFFLINE:
            // [SO: TOLERÂNCIA A FALHAS] Considerado morto: as impressoras dele "falham" e os trabalhos em
            // andamento voltam para a fila (só com as páginas confirmadas: "pelo menos uma vez").
            monitor.registrar(TipoEvento::WORKER_OFFLINE, worker->nome,
                              transicao + "; trabalhos em andamento voltam para a fila");
            for (const auto& impressora : worker->impressoras) {
                impressora->registrarFalha(MotivoInterrupcao::FALHA_DO_WORKER);
            }
            break;

        case EstadoWorker::RECOVERING:
            monitor.registrar(TipoEvento::WORKER_RECUPERANDO, worker->nome,
                              transicao + "; ainda não recebe trabalhos");
            break;

        case EstadoWorker::ONLINE:
            if (anterior == EstadoWorker::RECOVERING) {
                // Voltou de uma queda: as impressoras são "reiniciadas" (COM_FALHA -> DISPONIVEL).
                for (const auto& impressora : worker->impressoras) impressora->reparar();
                monitor.registrar(TipoEvento::WORKER_RECUPERADO, worker->nome,
                                  transicao + "; impressoras reiniciadas e disponíveis");
            } else {
                monitor.registrar(TipoEvento::WORKER_NORMALIZADO, worker->nome, transicao);
            }
            // [SO: MONITOR] Há impressoras disponíveis de novo: acorda o Escalonador.
            cvImpressoraLivre.notify_all();
            break;
    }
}

// Fotografia de todos os workers (com as fotos das impressoras), lida com a trava do registro.
std::vector<FotoWorker> GerenciadorImpressoras::foto() const {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    std::vector<FotoWorker> fotos;
    for (const Worker& worker : workers) {
        FotoWorker foto;
        foto.id = worker.id;
        foto.nome = worker.nome;
        foto.estado = worker.estado;
        foto.falhaSimulada = worker.falhaSimulada;
        foto.atrasoDoHeartbeat = relogio.agora() - worker.ultimoHeartbeat;
        for (const auto& impressora : worker.impressoras) {
            // Ordem das travas: registro -> impressora (impressora->foto() trava o mutex da impressora).
            foto.impressoras.push_back(impressora->foto());
            foto.capacidade += impressora->velocidade();
            // [C++] .back() = o último elemento da lista (≈ list.get(list.size() - 1)).
            if (foto.impressoras.back().trabalho.has_value()) foto.trabalhosAtivos++;
        }
        fotos.push_back(std::move(foto));
    }
    return fotos;
}

// -----------------------------------------------------------------------------------------------------
// encerrar: pede ENCERRAMENTO a todas as impressoras (inclusive as que estão saindo) e faz join de todas.
// -----------------------------------------------------------------------------------------------------
void GerenciadorImpressoras::encerrar() {
    std::vector<std::shared_ptr<Impressora>> todas;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        encerrando = true;
        todas = saindo;   // as que já estavam em remoção também precisam encerrar
        for (const Worker& worker : workers) {
            todas.insert(todas.end(), worker.impressoras.begin(), worker.impressoras.end());
        }
        for (const auto& impressora : todas) {
            impressora->solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
        }
    }
    // [SO: MONITOR] Acorda o Escalonador (ele vê "encerrando" e termina).
    cvImpressoraLivre.notify_all();
    // [SO: JOIN] Espera todas as threads de impressora, FORA da trava.
    for (const auto& impressora : todas) impressora->aguardarTermino();
}

// Procura um worker pelo id. Devolve o ENDEREÇO dele dentro do vector, ou nullptr se não existir.
// [C++] "&worker" = o endereço do objeto (para devolver um ponteiro para ele, sem copiar).
Worker* GerenciadorImpressoras::buscarWorker(int idWorker) {
    for (Worker& worker : workers) {
        if (worker.id == idWorker) return &worker;
    }
    return nullptr;
}

// Procura uma impressora pelo id em todos os workers.
std::shared_ptr<Impressora> GerenciadorImpressoras::buscarImpressora(int idImpressora) {
    for (const Worker& worker : workers) {
        for (const auto& impressora : worker.impressoras) {
            if (impressora->id() == idImpressora) return impressora;
        }
    }
    return nullptr;
}
