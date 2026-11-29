#include "nucleo/GerenciadorImpressoras.hpp"

#include <algorithm>
#include <memory>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"

GerenciadorImpressoras::GerenciadorImpressoras(const Relogio& relogio, Spooler& spooler,
                                               Monitoramento& monitor)
    : relogio(relogio), spooler(spooler), monitor(monitor) {}

GerenciadorImpressoras::~GerenciadorImpressoras() {
    // Garante que nenhuma thread de impressora sobreviva ao gerenciador.
    pararDespacho();
    encerrarImpressoras();
}

// =============================================================================
// WORKERS
// =============================================================================
int GerenciadorImpressoras::adicionarWorker(const std::string& nome) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    if (despachoParado) return 0;

    Worker worker;
    worker.id = proximoIdWorker++;
    worker.nome = nome.empty() ? "worker-" + std::to_string(worker.id) : nome;
    worker.estado = EstadoWorker::ONLINE;
    worker.ultimoHeartbeat = relogio.agora();
    int id = worker.id;
    monitor.registrar(TipoEvento::WORKER_ADICIONADO, worker.nome,
                      "worker #" + std::to_string(id) + " adicionado (ONLINE)");
    workers.push_back(std::move(worker));
    return id;
}

bool GerenciadorImpressoras::removerWorker(int idWorker) {
    std::vector<std::unique_ptr<Impressora>> impressoras;
    std::string nome;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        if (despachoParado) return false;
        auto item = std::find_if(workers.begin(), workers.end(),
                                 [&](const Worker& w) { return w.id == idWorker; });
        if (item == workers.end()) return false;

        nome = item->nome;
        impressoras = std::move(item->impressoras);  // as impressoras saem do registro
        workers.erase(item);
        // Remoção administrativa: trabalhos em andamento voltam para a fila
        // sem contar como falha (mesma regra da remoção de impressora).
        for (auto& impressora : impressoras) {
            impressora->solicitarEncerramento(MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
        }
    }
    // FORA da trava: espera cada thread terminar (veja o cabeçalho).
    for (auto& impressora : impressoras) impressora->aguardarTermino();

    monitor.registrar(TipoEvento::WORKER_REMOVIDO, nome,
                      "worker removido com " + std::to_string(impressoras.size()) +
                          " impressora(s); trabalhos em andamento voltaram para a fila");
    return true;
    // 'impressoras' é destruído aqui: as threads já terminaram, então é seguro.
}

bool GerenciadorImpressoras::simularFalhaDoWorker(int idWorker) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->falhaSimulada) return false;

    // A "máquina caiu": ela para de mandar heartbeat e as impressoras dela não
    // conseguem mais confirmar páginas. O CORE ainda não sabe disso — quem vai
    // perceber (depois de um tempo) é o VerificadorDeSaude.
    worker->falhaSimulada = true;
    for (auto& impressora : worker->impressoras) impressora->definirComunicacao(false);
    monitor.registrar(TipoEvento::WORKER_FALHA_SIMULADA, worker->nome,
                      "worker parou de responder (falha simulada): sem heartbeat e sem confirmação de páginas");
    return true;
}

bool GerenciadorImpressoras::recuperarWorker(int idWorker) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || !worker->falhaSimulada) return false;

    worker->falhaSimulada = false;
    for (auto& impressora : worker->impressoras) impressora->definirComunicacao(true);
    monitor.registrar(TipoEvento::WORKER_VOLTOU_A_RESPONDER, worker->nome,
                      "worker voltou a responder; o verificador de saúde decide quando ele volta a ONLINE");
    return true;
}

int GerenciadorImpressoras::idDoPrimeiroWorker() const {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    return workers.empty() ? 0 : workers.front().id;
}

// =============================================================================
// IMPRESSORAS
// =============================================================================
int GerenciadorImpressoras::adicionarImpressora(const std::string& nome, double velocidade, int idWorker) {
    if (velocidade <= 0.0) return 0;

    std::lock_guard<std::mutex> trava(mutexRegistro);
    if (despachoParado) return 0;
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr) return 0;

    int id = proximoIdImpressora++;
    std::string nomeFinal = nome.empty() ? "Imp" + std::to_string(id) : nome;

    // A impressora recebe uma função para avisar que ficou livre. Ela não
    // conhece o gerenciador; só sabe "chamar o aviso" (baixo acoplamento).
    auto impressora = std::make_unique<Impressora>(
        id, nomeFinal, velocidade, worker->id, worker->nome, relogio, spooler, monitor,
        [this] { avisarQueImpressoraFicouLivre(); });
    impressora->definirComunicacao(!worker->falhaSimulada);
    impressora->iniciar();  // cria a thread da impressora

    // Registramos o evento ANTES de acordar o escalonador para o log sair na ordem certa.
    monitor.registrar(TipoEvento::IMPRESSORA_ADICIONADA, "Impressora " + nomeFinal,
                      "#" + std::to_string(id) + ", " + decimal(velocidade) + " pág/s, no " +
                          worker->nome + "; entra DISPONIVEL");
    worker->impressoras.push_back(std::move(impressora));

    cvImpressoraLivre.notify_all();  // nova impressora livre: acorda o Escalonador
    return id;
}

bool GerenciadorImpressoras::removerImpressora(int idImpressora, bool graciosa) {
    std::unique_ptr<Impressora> removida;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        if (despachoParado) return false;
        for (Worker& worker : workers) {
            auto item = std::find_if(worker.impressoras.begin(), worker.impressoras.end(),
                                     [&](const std::unique_ptr<Impressora>& i) { return i->id() == idImpressora; });
            if (item != worker.impressoras.end()) {
                removida = std::move(*item);
                worker.impressoras.erase(item);
                break;
            }
        }
        if (!removida) return false;

        // (1) Daqui em diante o Escalonador já não enxerga esta impressora.
        // Imediata: interrompe o trabalho atual (ele volta para a fila).
        // Graciosa: termina o trabalho atual e só então sai.
        removida->solicitarEncerramento(graciosa ? MotivoInterrupcao::NENHUM
                                                 : MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
    }
    // (2) FORA da trava: espera a thread da impressora terminar (join).
    removida->aguardarTermino();

    monitor.registrar(TipoEvento::IMPRESSORA_REMOVIDA, "Impressora " + removida->nome(),
                      graciosa ? "removida (graciosa: terminou o trabalho atual antes de sair)"
                               : "removida (imediata)");
    return true;
    // (3) 'removida' é destruída aqui, com a thread já encerrada.
}

bool GerenciadorImpressoras::falharImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Impressora* impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_COM_FALHA, "Impressora " + impressora->nome(),
                      "falha simulada (ex.: papel atolado): interrompe o trabalho atual e fica COM_FALHA");
    impressora->registrarFalha(MotivoInterrupcao::FALHA_DA_IMPRESSORA);
    return true;
}

bool GerenciadorImpressoras::repararImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Impressora* impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr || !impressora->reparar()) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_REPARADA, "Impressora " + impressora->nome(),
                      "reparada: volta a DISPONIVEL");
    cvImpressoraLivre.notify_all();  // ficou livre: acorda o Escalonador
    return true;
}

// =============================================================================
// ESCALONADOR
// =============================================================================
std::unique_lock<std::mutex> GerenciadorImpressoras::aguardarImpressoraLivre() {
    std::unique_lock<std::mutex> trava(mutexRegistro);
    // ESPERA CONDICIONAL: wait() solta a trava enquanto dorme e trava de novo
    // ao acordar. O predicado é verificado de novo a cada despertar, então
    // acordar "à toa" (notificação espúria) não causa erro.
    cvImpressoraLivre.wait(trava, [this] { return despachoParado || !listarLivres().empty(); });
    return trava;  // devolvida FECHADA
}

std::vector<Impressora*> GerenciadorImpressoras::impressorasLivres(
    const std::unique_lock<std::mutex>& travaDoRegistro) {
    if (!travaDoRegistro.owns_lock() || travaDoRegistro.mutex() != &mutexRegistro || despachoParado) {
        return {};
    }
    return listarLivres();
}

void GerenciadorImpressoras::avisarQueImpressoraFicouLivre() {
    // Por que travar só para notificar? Para evitar o "AVISO PERDIDO"
    // (lost wakeup): se o Escalonador acabou de ver "nenhuma impressora livre"
    // e ainda não começou a dormir, um notify feito nesse intervalo se perderia
    // e ele dormiria para sempre. Como o Escalonador segura esta trava desde a
    // verificação até dormir, travar aqui garante que o aviso chega depois.
    std::lock_guard<std::mutex> trava(mutexRegistro);
    cvImpressoraLivre.notify_all();
}

// =============================================================================
// VERIFICADOR DE SAÚDE
// =============================================================================
std::vector<SaudeDoWorker> GerenciadorImpressoras::lerSaudeDosWorkers() const {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    std::vector<SaudeDoWorker> resultado;
    for (const Worker& worker : workers) {
        resultado.push_back({worker.id, worker.nome, worker.estado, worker.ultimoHeartbeat, worker.falhaSimulada});
    }
    return resultado;
}

void GerenciadorImpressoras::registrarHeartbeat(int idWorker, double instante) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker != nullptr) worker->ultimoHeartbeat = instante;
}

void GerenciadorImpressoras::mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado,
                                                 const std::string& motivo) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->estado == novoEstado) return;

    const EstadoWorker anterior = worker->estado;
    worker->estado = novoEstado;
    const std::string transicao =
        std::string(nomeDoEstado(anterior)) + " -> " + nomeDoEstado(novoEstado) + " (" + motivo + ")";

    switch (novoEstado) {
        case EstadoWorker::DEGRADED:
            monitor.registrar(TipoEvento::WORKER_DEGRADADO, worker->nome,
                              transicao + "; não recebe trabalhos novos");
            break;

        case EstadoWorker::OFFLINE:
            // Worker declarado morto: INTERROMPE os trabalhos das impressoras
            // dele. Eles voltam para a fila com o progresso confirmado e
            // contam como falha (podem acabar na DLQ).
            monitor.registrar(TipoEvento::WORKER_OFFLINE, worker->nome,
                              transicao + "; trabalhos em andamento voltam para a fila");
            for (auto& impressora : worker->impressoras) {
                impressora->registrarFalha(MotivoInterrupcao::FALHA_DO_WORKER);
            }
            break;

        case EstadoWorker::RECOVERING:
            monitor.registrar(TipoEvento::WORKER_RECUPERANDO, worker->nome,
                              transicao + "; ainda não recebe trabalhos");
            break;

        case EstadoWorker::ONLINE:
            if (anterior == EstadoWorker::RECOVERING || anterior == EstadoWorker::OFFLINE) {
                // Ao voltar, o worker reinicia todas as suas impressoras.
                for (auto& impressora : worker->impressoras) impressora->reparar();
                monitor.registrar(TipoEvento::WORKER_RECUPERADO, worker->nome,
                                  transicao + "; impressoras reiniciadas e disponíveis");
            } else {
                monitor.registrar(TipoEvento::WORKER_NORMALIZADO, worker->nome, transicao);
            }
            cvImpressoraLivre.notify_all();  // impressoras dele voltam a contar
            break;
    }
}

// =============================================================================
// CONSULTAS E ENCERRAMENTO
// =============================================================================
std::vector<FotoWorker> GerenciadorImpressoras::foto() const {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const double agora = relogio.agora();
    std::vector<FotoWorker> fotos;
    for (const Worker& worker : workers) {
        FotoWorker foto;
        foto.id = worker.id;
        foto.nome = worker.nome;
        foto.estado = worker.estado;
        foto.falhaSimulada = worker.falhaSimulada;
        foto.atrasoDoHeartbeat = agora - worker.ultimoHeartbeat;
        foto.capacidade = worker.capacidade();
        for (const auto& impressora : worker.impressoras) {
            FotoImpressora fotoImpressora = impressora->foto();  // trava registro -> impressora (ordem certa)
            if (fotoImpressora.trabalho.has_value()) foto.trabalhosAtivos++;
            foto.impressoras.push_back(std::move(fotoImpressora));
        }
        fotos.push_back(std::move(foto));
    }
    return fotos;
}

void GerenciadorImpressoras::pararDespacho() {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    despachoParado = true;
    cvImpressoraLivre.notify_all();
}

void GerenciadorImpressoras::encerrarImpressoras() {
    std::vector<Impressora*> todas;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        if (impressorasEncerradas) return;
        impressorasEncerradas = true;
        despachoParado = true;  // ninguém mais adiciona/remove impressoras
        for (Worker& worker : workers) {
            for (auto& impressora : worker.impressoras) {
                impressora->solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
                todas.push_back(impressora.get());
            }
        }
    }
    // join FORA da trava. Os objetos continuam existindo (para o relatório
    // final); só as threads terminam. Ninguém mais remove impressoras porque
    // 'despachoParado' está ligado, então os ponteiros continuam válidos.
    for (Impressora* impressora : todas) impressora->aguardarTermino();
}

// =============================================================================
// AUXILIARES (exigem mutexRegistro travado)
// =============================================================================
Worker* GerenciadorImpressoras::buscarWorker(int idWorker) {
    for (Worker& worker : workers) {
        if (worker.id == idWorker) return &worker;
    }
    return nullptr;
}

Impressora* GerenciadorImpressoras::buscarImpressora(int idImpressora) {
    for (Worker& worker : workers) {
        for (auto& impressora : worker.impressoras) {
            if (impressora->id() == idImpressora) return impressora.get();
        }
    }
    return nullptr;
}

std::vector<Impressora*> GerenciadorImpressoras::listarLivres() const {
    std::vector<Impressora*> livres;
    for (const Worker& worker : workers) {
        if (!worker.recebeTrabalhos()) continue;  // só workers ONLINE recebem trabalho
        for (const auto& impressora : worker.impressoras) {
            if (impressora->estaDisponivel()) livres.push_back(impressora.get());
        }
    }
    return livres;
}
