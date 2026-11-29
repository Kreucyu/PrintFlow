#include "gui/PonteNucleo.hpp"

#include "gui/Coletor.hpp"
#include "gui/Executor.hpp"

PonteNucleo::PonteNucleo(QObject* pai) : QObject(pai) {
    registrarTiposDaPonte();
}

PonteNucleo::~PonteNucleo() {
    if (!iniciada || finalizada) return;
    // Caminho de emergência: o programa está saindo sem ter chamado finalizar().
    // Aqui (e só aqui) a thread atual espera tudo terminar. As chamadas são
    // idempotentes: repetir finalizar()/parar() não causa problema.
    if (executor != nullptr && threadExecutor.isRunning()) {
        QMetaObject::invokeMethod(executor, [e = executor] { e->finalizar(); }, Qt::BlockingQueuedConnection);
    }
    if (coletor != nullptr && threadColetor.isRunning()) {
        QMetaObject::invokeMethod(coletor, [c = coletor] { c->parar(); }, Qt::BlockingQueuedConnection);
    }
    encerrarThreads();
    finalizada = true;
}

void PonteNucleo::iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs) {
    if (iniciada) return;
    iniciada = true;

    coletor = new Coletor(intervaloDeColetaMs, guiOcupada);
    executor = new Executor();
    coletor->moveToThread(&threadColetor);    // a partir daqui, os slots do Coletor
    executor->moveToThread(&threadExecutor);  // e do Executor rodam nas threads deles
    threadColetor.setObjectName("PrintFlow-Coletor");
    threadExecutor.setObjectName("PrintFlow-Executor");

    // Coletor -> GUI: fotos prontas. Como os objetos estão em threads
    // diferentes, o Qt entrega o sinal como MENSAGEM na fila da GUI (queued).
    connect(coletor, &Coletor::estadoAtualizado, this, &PonteNucleo::receberPacote);

    // Executor -> Coletor: "agora observe esta simulação".
    connect(executor, &Executor::simulacaoTrocada, coletor, &Coletor::definirSimulacao);

    // Executor -> GUI: andamento dos comandos.
    connect(executor, &Executor::simulacaoCriada, this, [this](SimulacaoFraca simulacao) {
        criadas.push_back(std::move(simulacao));
    });
    connect(executor, &Executor::comandoIniciado, this, [this](int id, QString descricao) {
        emit comandoIniciado(id, descricao);
    });
    connect(executor, &Executor::comandoConcluido, this, &PonteNucleo::aoConcluirComando);

    // Encerramento em cadeia: Executor encerra o núcleo -> Coletor para -> threads saem.
    connect(executor, &Executor::finalizado, this, [this] {
        QMetaObject::invokeMethod(coletor, [c = coletor] { c->parar(); }, Qt::QueuedConnection);
    });
    connect(coletor, &Coletor::parado, this, [this] {
        encerrarThreads();
        finalizada = true;
        emit finalizacaoConcluida();
    });

    threadColetor.start();
    threadExecutor.start();
    QMetaObject::invokeMethod(coletor, [c = coletor] { c->iniciar(); }, Qt::QueuedConnection);
    novaSimulacao(configuracaoInicial, false);
}

// =============================================================================
// Pedidos: só colocam uma mensagem na fila do Executor e voltam na hora.
// =============================================================================
int PonteNucleo::registrarPedido(const QString& descricao) {
    descricoesPendentes.push_back(descricao);
    avisarAtividade();  // o indicador "Executando..." aparece na hora do clique
    return proximoIdComando++;
}

void PonteNucleo::avisarAtividade() {
    emit atividadeMudou(comandosPendentes(), comandoEmExecucao());
}

int PonteNucleo::enviarComando(const QString& descricao, AcaoDeComando acao) {
    if (!iniciada || finalizando) return 0;
    int id = registrarPedido(descricao);
    QMetaObject::invokeMethod(
        executor, [e = executor, id, descricao, acao = std::move(acao)] { e->executar(id, descricao, acao); },
        Qt::QueuedConnection);
    return id;
}

int PonteNucleo::novaSimulacao(const Configuracao& configuracao, bool montarDemonstracao) {
    if (!iniciada || finalizando) return 0;
    int id = registrarPedido(montarDemonstracao ? "Nova simulação (com demonstração)" : "Nova simulação");
    QMetaObject::invokeMethod(
        executor, [e = executor, id, configuracao, montarDemonstracao] { e->novaSimulacao(id, configuracao, montarDemonstracao); },
        Qt::QueuedConnection);
    return id;
}

int PonteNucleo::encerrarSimulacao() {
    if (!iniciada || finalizando) return 0;
    int id = registrarPedido("Encerrar simulação");
    QMetaObject::invokeMethod(executor, [e = executor, id] { e->encerrarSimulacao(id); }, Qt::QueuedConnection);
    return id;
}

void PonteNucleo::finalizar() {
    if (!iniciada) {
        finalizada = true;
        emit finalizacaoConcluida();
        return;
    }
    if (finalizando) return;
    finalizando = true;  // daqui em diante nenhum comando novo é aceito
    // Entra no FIM da fila do Executor: os comandos já pedidos terminam antes.
    QMetaObject::invokeMethod(executor, [e = executor] { e->finalizar(); }, Qt::QueuedConnection);
}

// =============================================================================
// Recebimento (sempre na thread da GUI)
// =============================================================================
void PonteNucleo::receberPacote(PacotePtr pacote) {
    if (!finalizada) emit estadoAtualizado(pacote);  // as páginas desenham aqui (chamadas diretas)
    guiOcupada.store(false);                         // pronto: o Coletor pode mandar o próximo
}

void PonteNucleo::aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem) {
    if (!descricoesPendentes.empty()) descricoesPendentes.pop_front();  // terminou o da frente (FIFO)
    emit comandoConcluido(idComando, descricao, ok, mensagem);
    avisarAtividade();
}

void PonteNucleo::encerrarThreads() {
    // Neste ponto o Executor já encerrou o núcleo e o Coletor já parou:
    // as duas threads estão ociosas, então quit()+wait() retornam na hora.
    threadColetor.quit();
    threadExecutor.quit();
    threadColetor.wait();
    threadExecutor.wait();
    delete coletor;  // seguro: as threads deles já terminaram
    delete executor;
    coletor = nullptr;
    executor = nullptr;
}
