// =====================================================================================================
// ARQUIVO: PonteNucleo.cpp
//
// O QUE É: a implementação da PonteNucleo (ver PonteNucleo.hpp). Tudo aqui roda na thread da janela.
//
// CONCEITOS DE SO: [SO: THREAD] (start/quit/wait), [SO: JOIN], [SO: TROCA DE MENSAGENS] (assíncrona com
// QueuedConnection e síncrona com BlockingQueuedConnection), [SO: BACKPRESSURE] (guiOcupada).
// =====================================================================================================
#include "gui/PonteNucleo.hpp"

#include "gui/Coletor.hpp"
#include "gui/Executor.hpp"

PonteNucleo::PonteNucleo(QObject* pai) : QObject(pai) {
    registrarTiposDaPonte();   // o Qt precisa conhecer nossos tipos antes de levá-los entre threads
}

// Destrutor: caso de segurança, se o objeto for destruído sem ter passado por finalizar().
PonteNucleo::~PonteNucleo() {
    if (!iniciada || finalizada) return;
    // [SO: TROCA DE MENSAGENS] BlockingQueuedConnection = mensagem SÍNCRONA: a thread da janela manda o
    // pedido para a outra thread e FICA PARADA até ele terminar (≈ um Send bloqueante / "rendezvous").
    // Primeiro o Executor encerra a simulação; depois o Coletor para.
    QMetaObject::invokeMethod(executor, &Executor::finalizar, Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(coletor, &Coletor::parar, Qt::BlockingQueuedConnection);
    encerrarThreads();
}

void PonteNucleo::iniciar(const Configuracao& configuracaoInicial, int intervaloDeColetaMs) {
    if (iniciada) return;
    iniciada = true;

    // Cria os dois objetos (ainda na thread da janela) e os MUDA para as threads deles.
    // Depois do moveToThread, os slots desses objetos passam a rodar nas threads novas.
    coletor = new Coletor(intervaloDeColetaMs, guiOcupada);
    executor = new Executor();
    coletor->moveToThread(&threadColetor);
    executor->moveToThread(&threadExecutor);
    threadColetor.setObjectName("PrintFlow-Coletor");    // nome que aparece no depurador
    threadExecutor.setObjectName("PrintFlow-Executor");

    // As "linhas" de troca de mensagens. Como origem e destino estão em threads DIFERENTES, o Qt usa
    // automaticamente uma conexão ENFILEIRADA: o sinal vira uma mensagem na fila da thread de destino.
    //   Coletor  -> Ponte    : chegou um pacote novo
    //   Executor -> Coletor  : troque de simulação
    //   Executor -> Ponte    : guarde a simulação criada / um comando terminou
    //   Executor -> Coletor  : o Executor terminou de finalizar, agora pare você
    //   Coletor  -> Ponte    : o Coletor parou, pode encerrar as threads
    connect(coletor, &Coletor::estadoAtualizado, this, &PonteNucleo::receberPacote);
    connect(executor, &Executor::simulacaoTrocada, coletor, &Coletor::definirSimulacao);
    connect(executor, &Executor::simulacaoCriada, this, [this](SimulacaoFraca nova) { criadas.push_back(nova); });
    connect(executor, &Executor::comandoConcluido, this, &PonteNucleo::aoConcluirComando);
    connect(executor, &Executor::finalizado, coletor, &Coletor::parar);
    connect(coletor, &Coletor::parado, this, [this] {
        // Último passo da cadeia de encerramento: as duas threads já não têm trabalho; fazemos o join.
        encerrarThreads();
        finalizada = true;
        emit finalizacaoConcluida();
    });

    // [SO: THREAD] start() cria a thread de verdade (≈ thread.start() do Java/C#). Cada uma fica rodando
    // o próprio laço de eventos, esperando mensagens.
    threadColetor.start();
    threadExecutor.start();
    // Mensagem assíncrona: "Coletor, ligue seu timer" (vai rodar na thread do Coletor).
    QMetaObject::invokeMethod(coletor, &Coletor::iniciar, Qt::QueuedConnection);
    novaSimulacao(configuracaoInicial, false);
}

// Coloca um pedido na fila do Executor. "tarefa" é uma função que recebe o número do pedido.
int PonteNucleo::enfileirar(const QString& descricao, std::function<void(int)> tarefa) {
    if (!iniciada || finalizando) return 0;   // 0 = pedido recusado (programa fechando)
    const int id = proximoIdComando++;
    descricoesPendentes.push_back(descricao);
    avisarAtividade();
    // [SO: TROCA DE MENSAGENS] Send assíncrono: a lambda é colocada na fila de eventos da thread
    // Executor e esta função retorna NA HORA, sem esperar. A janela continua livre.
    // [C++] "[id, tarefa = std::move(tarefa)]" = a lambda leva CÓPIAS (por valor) do que precisa, porque
    //       vai rodar mais tarde, em outra thread, quando esta função já terminou.
    QMetaObject::invokeMethod(executor, [id, tarefa = std::move(tarefa)] { tarefa(id); }, Qt::QueuedConnection);
    return id;
}

// As três funções abaixo só "embrulham" cada pedido numa tarefa e chamam enfileirar.
// [C++] "e = executor" copia o ponteiro para dentro da lambda (por valor).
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

// Avisa a janela quantos pedidos estão na fila e qual está sendo executado (o primeiro da fila).
void PonteNucleo::avisarAtividade() {
    emit atividadeMudou(comandosPendentes(), descricoesPendentes.empty() ? QString() : descricoesPendentes.front());
}

// Encerramento ORDENADO e assíncrono (a janela não trava enquanto o núcleo encerra):
//   1) Ponte  -> Executor : finalizar   (encerra a simulação: join das threads do núcleo)
//   2) Executor -> Coletor: parar       (desliga o timer)
//   3) Coletor -> Ponte   : parado      (quit + wait das duas threads e "finalizacaoConcluida")
void PonteNucleo::finalizar() {
    if (!iniciada) {
        finalizada = true;
        emit finalizacaoConcluida();
        return;
    }
    if (finalizando) return;   // pedido repetido: ignora
    finalizando = true;        // a partir daqui, enfileirar() recusa novos pedidos
    QMetaObject::invokeMethod(executor, &Executor::finalizar, Qt::QueuedConnection);
}

// [SO: TROCA DE MENSAGENS] Receive: chegou o pacote do Coletor (já estamos na thread da janela).
void PonteNucleo::receberPacote(PacotePtr pacote) {
    // A janela está na MESMA thread da Ponte, então este emit chama a janela diretamente e só volta
    // depois que ela terminou de desenhar.
    if (!finalizada) emit estadoAtualizado(pacote);
    // [SO: BACKPRESSURE] só agora a janela está livre: libera o Coletor para mandar o próximo pacote.
    guiOcupada = false;
}

// Chegou a resposta de um comando. O Executor atende em ordem FIFO, então a resposta é sempre do
// pedido mais antigo da fila: basta tirar o primeiro (pop_front).
void PonteNucleo::aoConcluirComando(int idComando, QString descricao, bool ok, QString mensagem) {
    if (!descricoesPendentes.empty()) descricoesPendentes.pop_front();
    emit comandoConcluido(idComando, descricao, ok, mensagem);
    avisarAtividade();
}

// [SO: JOIN] quit() pede para o laço de eventos da thread terminar; wait() ESPERA a thread acabar
// (≈ thread.join() do Java / thread.Join() do C#). Só depois disso é seguro apagar os objetos.
void PonteNucleo::encerrarThreads() {
    threadColetor.quit();
    threadExecutor.quit();
    threadColetor.wait();
    threadExecutor.wait();
    delete coletor;     // [C++] delete = libera o objeto criado com new (não há coletor de lixo)
    delete executor;
    coletor = nullptr;
    executor = nullptr;
}
