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

GerenciadorImpressoras::~GerenciadorImpressoras() {
    encerrar();
}

int GerenciadorImpressoras::adicionarWorker(const std::string& nome) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    if (encerrando || !validarTexto("nome do worker", nome).empty()) return 0;
    return criarWorker(nome);
}

int GerenciadorImpressoras::criarWorker(const std::string& nome) {
    Worker worker;
    worker.id = proximoIdWorker++;
    worker.nome = nome.empty() ? "worker-" + std::to_string(worker.id) : nome;
    worker.ultimoHeartbeat = relogio.agora();
    workers.push_back(worker);
    monitor.registrar(TipoEvento::WORKER_ADICIONADO, worker.nome,
                      "worker #" + std::to_string(worker.id) + " adicionado (ONLINE)");
    return worker.id;
}

bool GerenciadorImpressoras::removerWorker(int idWorker) {
    std::string nome;
    std::vector<std::shared_ptr<Impressora>> impressoras;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        Worker* worker = buscarWorker(idWorker);
        if (encerrando || worker == nullptr) return false;

        nome = worker->nome;
        impressoras = worker->impressoras;
        std::erase_if(workers, [&](const Worker& w) { return w.id == idWorker; });

        for (const auto& impressora : impressoras) {
            saindo.push_back(impressora);
            impressora->solicitarEncerramento(MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
        }
    }

    esperarSaida(impressoras);
    monitor.registrar(TipoEvento::WORKER_REMOVIDO, nome,
                      "worker removido com " + std::to_string(impressoras.size()) +
                          " impressora(s); trabalhos em andamento voltaram para a fila");
    return true;
}

bool GerenciadorImpressoras::simularFalhaDoWorker(int idWorker) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->falhaSimulada) return false;

    worker->falhaSimulada = true;
    for (const auto& impressora : worker->impressoras) impressora->definirComunicacao(false);
    for (const auto& impressora : saindo) {
        if (impressora->idWorker() == idWorker) impressora->definirComunicacao(false);
    }
    monitor.registrar(TipoEvento::WORKER_FALHA_SIMULADA, worker->nome,
                      "worker parou de responder (falha simulada): sem heartbeat e sem confirmação de páginas");
    return true;
}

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

int GerenciadorImpressoras::adicionarImpressora(const std::string& nome, double velocidade, int idWorker) {
    if (!validarVelocidade(velocidade).empty() || !validarTexto("nome da impressora", nome).empty()) return 0;

    std::lock_guard<std::mutex> trava(mutexRegistro);
    if (encerrando) return 0;
    if (idWorker == 0) idWorker = workers.empty() ? criarWorker("") : workers.front().id;
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr) return 0;

    const int id = proximoIdImpressora++;
    const std::string nomeFinal = nome.empty() ? "Imp" + std::to_string(id) : nome;
    auto impressora = std::make_shared<Impressora>(id, nomeFinal, velocidade, worker->id, relogio, spooler,
                                                   monitor, [this] { avisarQueImpressoraFicouLivre(); });
    impressora->definirComunicacao(!worker->falhaSimulada);
    impressora->iniciar();
    worker->impressoras.push_back(impressora);

    monitor.registrar(TipoEvento::IMPRESSORA_ADICIONADA, "Impressora " + nomeFinal,
                      "#" + std::to_string(id) + ", " + decimal(velocidade) + " pág/s, no " +
                          worker->nome + "; entra DISPONIVEL");
    cvImpressoraLivre.notify_all();
    return id;
}

bool GerenciadorImpressoras::removerImpressora(int idImpressora, bool graciosa) {
    std::shared_ptr<Impressora> impressora;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        impressora = buscarImpressora(idImpressora);
        if (encerrando || impressora == nullptr) return false;

        for (Worker& worker : workers) std::erase(worker.impressoras, impressora);
        saindo.push_back(impressora);
        impressora->solicitarEncerramento(graciosa ? MotivoInterrupcao::NENHUM
                                                   : MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
    }

    esperarSaida({impressora});
    monitor.registrar(TipoEvento::IMPRESSORA_REMOVIDA, "Impressora " + impressora->nome(),
                      graciosa ? "removida (graciosa)" : "removida (imediata)");
    return true;
}

void GerenciadorImpressoras::esperarSaida(const std::vector<std::shared_ptr<Impressora>>& impressoras) {
    for (const auto& impressora : impressoras) {
        impressora->aguardarTermino();
        std::lock_guard<std::mutex> trava(mutexRegistro);
        std::erase(saindo, impressora);
    }
}

bool GerenciadorImpressoras::falharImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const auto impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_COM_FALHA, "Impressora " + impressora->nome(),
                      "falha simulada (ex.: papel atolado): interrompe o trabalho atual e fica COM_FALHA");
    impressora->registrarFalha(MotivoInterrupcao::FALHA_DA_IMPRESSORA);
    return true;
}

bool GerenciadorImpressoras::repararImpressora(int idImpressora) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const auto impressora = buscarImpressora(idImpressora);
    if (impressora == nullptr || !impressora->reparar()) return false;
    monitor.registrar(TipoEvento::IMPRESSORA_REPARADA, "Impressora " + impressora->nome(),
                      "reparada: volta a DISPONIVEL");
    cvImpressoraLivre.notify_all();
    return true;
}

ImpressorasLivres GerenciadorImpressoras::aguardarImpressorasLivres() {
    ImpressorasLivres livres{std::unique_lock<std::mutex>(mutexRegistro), {}};
    cvImpressoraLivre.wait(livres.trava, [&] {
        livres.lista = listarLivres();
        return encerrando || !livres.lista.empty();
    });
    return livres;
}

std::vector<Impressora*> GerenciadorImpressoras::listarLivres() const {
    std::vector<Impressora*> livres;
    if (encerrando) return livres;
    for (const Worker& worker : workers) {
        if (worker.estado != EstadoWorker::ONLINE) continue;
        for (const auto& impressora : worker.impressoras) {
            if (impressora->estaDisponivel()) livres.push_back(impressora.get());
        }
    }
    return livres;
}

void GerenciadorImpressoras::avisarQueImpressoraFicouLivre() {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    cvImpressoraLivre.notify_all();
}

std::vector<SaudeDoWorker> GerenciadorImpressoras::coletarHeartbeats() {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    const double agora = relogio.agora();
    std::vector<SaudeDoWorker> saude;
    for (Worker& worker : workers) {
        if (!worker.falhaSimulada) worker.ultimoHeartbeat = agora;
        saude.push_back({worker.id, worker.estado, agora - worker.ultimoHeartbeat});
    }
    return saude;
}

void GerenciadorImpressoras::mudarEstadoDoWorker(int idWorker, EstadoWorker novoEstado,
                                                 const std::string& motivo) {
    std::lock_guard<std::mutex> trava(mutexRegistro);
    Worker* worker = buscarWorker(idWorker);
    if (worker == nullptr || worker->estado == novoEstado) return;

    const EstadoWorker anterior = std::exchange(worker->estado, novoEstado);
    const std::string transicao =
        std::string(nomeDoEstado(anterior)) + " -> " + nomeDoEstado(novoEstado) + " (" + motivo + ")";

    switch (novoEstado) {
        case EstadoWorker::DEGRADED:
            monitor.registrar(TipoEvento::WORKER_DEGRADADO, worker->nome,
                              transicao + "; não recebe trabalhos novos");
            break;

        case EstadoWorker::OFFLINE:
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
                for (const auto& impressora : worker->impressoras) impressora->reparar();
                monitor.registrar(TipoEvento::WORKER_RECUPERADO, worker->nome,
                                  transicao + "; impressoras reiniciadas e disponíveis");
            } else {
                monitor.registrar(TipoEvento::WORKER_NORMALIZADO, worker->nome, transicao);
            }
            cvImpressoraLivre.notify_all();
            break;
    }
}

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
            foto.impressoras.push_back(impressora->foto());
            foto.capacidade += impressora->velocidade();
            if (foto.impressoras.back().trabalho.has_value()) foto.trabalhosAtivos++;
        }
        fotos.push_back(std::move(foto));
    }
    return fotos;
}

void GerenciadorImpressoras::encerrar() {
    std::vector<std::shared_ptr<Impressora>> todas;
    {
        std::lock_guard<std::mutex> trava(mutexRegistro);
        encerrando = true;
        todas = saindo;
        for (const Worker& worker : workers) {
            todas.insert(todas.end(), worker.impressoras.begin(), worker.impressoras.end());
        }
        for (const auto& impressora : todas) {
            impressora->solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
        }
    }
    cvImpressoraLivre.notify_all();
    for (const auto& impressora : todas) impressora->aguardarTermino();
}

Worker* GerenciadorImpressoras::buscarWorker(int idWorker) {
    for (Worker& worker : workers) {
        if (worker.id == idWorker) return &worker;
    }
    return nullptr;
}

std::shared_ptr<Impressora> GerenciadorImpressoras::buscarImpressora(int idImpressora) {
    for (const Worker& worker : workers) {
        for (const auto& impressora : worker.impressoras) {
            if (impressora->id() == idImpressora) return impressora;
        }
    }
    return nullptr;
}
