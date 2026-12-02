#include "gui/PonteNucleo.hpp"

#include "gui/Coletor.hpp"
#include "gui/Executor.hpp"

PonteNucleo::PonteNucleo(QObject* pai) : QObject(pai) {
    registrarTiposDaPonte();
}

PonteNucleo::~PonteNucleo() {
    if (!iniciada || finalizada) return;
    QMetaObject::invokeMethod(executor, &Executor::finalizar, Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(coletor, &Coletor::parar, Qt::BlockingQueuedConnection);
    encerrarThreads();
}

void PonteNucleo::iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs) {
    if (iniciada) return;
    iniciada = true;

    coletor = new Coletor(intervaloDeColetaMs, guiOcupada);
    executor = new Executor();
    coletor->moveToThread(&threadColetor);
    executor->moveToThread(&threadExecutor);
    threadColetor.setObjectName("PrintFlow-Coletor");
    threadExecutor.setObjectName("PrintFlow-Executor");

    connect(coletor, &Coletor::estadoAtualizado, this, &PonteNucleo::receberPacote);
    connect(executor, &Executor::simulacaoTrocada, coletor, &Coletor::definirSimulacao);
    connect(executor, &Executor::simulacaoCriada, this, [this](SimulacaoFraca nova) { criadas.push_back(nova); });
    connect(executor, &Executor::comandoConcluido, this, &PonteNucleo::aoConcluirComando);
    connect(executor, &Executor::finalizado, coletor, &Coletor::parar);
    connect(coletor, &Coletor::parado, this, [this] {
        encerrarThreads();
        finalizada = true;
        emit finalizacaoConcluida();
    });

    threadColetor.start();
    threadExecutor.start();
    QMetaObject::invokeMethod(coletor, &Coletor::iniciar, Qt::QueuedConnection);
    novaSimulacao(configuracaoInicial, false);
}

int PonteNucleo::enfileirar(const QString& descricao, std::function<void(int)> tarefa) {
    if (!iniciada || finalizando) return 0;
    const int id = proximoIdComando++;
    descricoesPendentes.push_back(descricao);
    avisarAtividade();
    QMetaObject::invokeMethod(executor, [id, tarefa = std::move(tarefa)] { tarefa(id); }, Qt::QueuedConnection);
    return id;
}

int PonteNucleo::enviarComando(const QString& descricao, AcaoDeComando acao) {
    return enfileirar(descricao, [e = executor, descricao, acao = std::move(acao)](int id) {
        e->executar(id, descricao, acao);
    });
}

int PonteNucleo::novaSimulacao(const Configuracao& configuracao, bool montarDemonstracao) {
    const QString descricao = montarDemonstracao ? "Nova simulação (com demonstração)" : "Nova simulação";
    return enfileirar(descricao, [e = executor, descricao, configuracao, montarDemonstracao](int id) {
        e->novaSimulacao(id, descricao, configuracao, montarDemonstracao);
    });
}

int PonteNucleo::encerrarSimulacao() {
    const QString descricao = "Encerrar simulação";
    return enfileirar(descricao, [e = executor, descricao](int id) { e->encerrarSimulacao(id, descricao); });
}

void PonteNucleo::avisarAtividade() {
    emit atividadeMudou(comandosPendentes(), descricoesPendentes.empty() ? QString() : descricoesPendentes.front());
}

void PonteNucleo::finalizar() {
    if (!iniciada) {
        finalizada = true;
        emit finalizacaoConcluida();
        return;
    }
    if (finalizando) return;
    finalizando = true;
    QMetaObject::invokeMethod(executor, &Executor::finalizar, Qt::QueuedConnection);
}

void PonteNucleo::receberPacote(PacotePtr pacote) {
    if (!finalizada) emit estadoAtualizado(pacote);
    guiOcupada = false;
}

void PonteNucleo::aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem) {
    if (!descricoesPendentes.empty()) descricoesPendentes.pop_front();
    emit comandoConcluido(idComando, descricao, ok, mensagem);
    avisarAtividade();
}

void PonteNucleo::encerrarThreads() {
    threadColetor.quit();
    threadExecutor.quit();
    threadColetor.wait();
    threadExecutor.wait();
    delete coletor;
    delete executor;
    coletor = nullptr;
    executor = nullptr;
}
