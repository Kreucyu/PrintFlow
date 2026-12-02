// =====================================================================================================
// ARQUIVO: Coletor.cpp
//
// O QUE É: a implementação do Coletor (ver Coletor.hpp). Tudo aqui roda na thread "PrintFlow-Coletor".
//
// CONCEITOS DE SO: [SO: TIMER], [SO: TROCA DE MENSAGENS], [SO: BACKPRESSURE], [SO: OBSERVABILIDADE].
// =====================================================================================================
#include "gui/Coletor.hpp"

#include <QTimer>

// [C++] Lista de inicialização ": intervaloMs(intervalo), guiOcupada(ocupada)" = preenche os campos antes
//       do corpo do construtor. É OBRIGATÓRIA para campos const e referências (&), como estes dois.
Coletor::Coletor(int intervalo, std::atomic<bool>& ocupada) : intervaloMs(intervalo), guiOcupada(ocupada) {}

// Por que o timer é criado aqui e não no construtor? Porque o construtor roda na thread da janela, e um
// QTimer pertence à thread em que foi criado. iniciar() é chamado por MENSAGEM, já dentro da thread do
// Coletor, então o timer "dispara" nesta thread.
void Coletor::iniciar() {
    timer = new QTimer(this);   // "this" como pai: o timer é apagado junto com o Coletor (sem delete manual)
    // [SO: TIMER] a cada intervaloMs o timer gera um "tique" e o Qt chama coletar() nesta thread.
    // [C++] connect(origem, &Classe::sinal, destino, &Classe::slot) ≈ "origem.Sinal += destino.Slot" do C#.
    connect(timer, &QTimer::timeout, this, &Coletor::coletar);
    timer->start(intervaloMs);
}

// Recebido (por mensagem) do Executor quando uma nova simulação é criada.
void Coletor::definirSimulacao(SimulacaoPtr nova) {
    // [C++] std::move = "transfere" o ponteiro em vez de copiar (não muda o contador de donos à toa).
    simulacao = std::move(nova);
    ultimaSequencia = 0;           // a simulação nova começa a numerar eventos do zero
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;
    coletar();                     // manda logo uma primeira foto, sem esperar o próximo tique
}

// Recebido (por mensagem) no encerramento do programa.
void Coletor::parar() {
    if (timer != nullptr) timer->stop();
    simulacao.reset();   // solta a simulação (shared_ptr: deixa de ser um dos donos)
    emit parado();       // [SO: TROCA DE MENSAGENS] avisa a PonteNucleo: "terminei, pode me encerrar"
}

// O coração do Coletor: roda a cada tique do timer.
void Coletor::coletar() {
    if (!simulacao) return;   // [C++] "!ponteiro" = "é nulo?" (≈ simulacao == null)

    // 1) Pede ao Monitoramento só os eventos com número de sequência MAIOR que o último lido.
    //    (eventosDesde trava o mutex do Monitoramento por dentro e devolve uma CÓPIA.)
    std::vector<Evento> novos = simulacao->sistema.monitoramento().eventosDesde(ultimaSequencia);
    if (!novos.empty()) {
        // Os eventos são numerados 1, 2, 3...; se o primeiro que chegou é maior que o esperado, alguns
        // foram apagados do buffer circular do Monitoramento antes de serem lidos: contamos como perdidos.
        long long esperado = ultimaSequencia + 1;
        if (novos.front().sequencia > esperado) perdidosAcumulados += novos.front().sequencia - esperado;
        ultimaSequencia = novos.back().sequencia;
        // [C++] "for (Evento& evento : novos)" ≈ foreach; o "&" evita copiar cada evento.
        for (Evento& evento : novos) eventosAcumulados.push_back(std::move(evento));
        // [SO: BACKPRESSURE] buffer limitado: se passou do máximo, joga fora os MAIS ANTIGOS.
        if (eventosAcumulados.size() > MAXIMO_DE_EVENTOS_ACUMULADOS) {
            size_t excesso = eventosAcumulados.size() - MAXIMO_DE_EVENTOS_ACUMULADOS;
            eventosAcumulados.erase(eventosAcumulados.begin(), eventosAcumulados.begin() + static_cast<long long>(excesso));
            descartadosAcumulados += static_cast<long long>(excesso);
        }
    }

    // 2) [SO: BACKPRESSURE] A janela ainda não terminou de desenhar o pacote anterior? Então não manda
    //    outro agora. Os eventos ficam acumulados e vão no próximo pacote. A janela nunca "engasga".
    if (guiOcupada) return;

    // 3) Monta o pacote (a mensagem) com uma FOTO do sistema.
    // [C++] make_shared<T>() ≈ "new T()" já dentro de um shared_ptr.
    auto pacote = std::make_shared<PacoteDeEstado>();
    pacote->idSimulacao = simulacao->id;
    pacote->configuracao = simulacao->sistema.configuracao();
    pacote->simulacaoEncerrada = simulacao->encerrada;
    pacote->foto = simulacao->sistema.foto(0);              // foto() trava as estruturas e COPIA tudo
    pacote->metricas = calcularMetricas(pacote->foto);       // calcula em cima da cópia, sem travas
    pacote->eventosNovos = std::move(eventosAcumulados);
    pacote->eventosPerdidos = perdidosAcumulados;
    pacote->eventosDescartados = descartadosAcumulados;
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;

    // 4) Marca "janela ocupada" ANTES de enviar. Quem volta para false é a PonteNucleo, na thread da
    //    janela, depois de entregar o pacote (PonteNucleo::receberPacote). É como um semáforo binário
    //    de 1 vaga entre o Coletor (produtor) e a janela (consumidor), feito com uma variável atômica.
    guiOcupada = true;
    // [SO: TROCA DE MENSAGENS] Send: o pacote vai para a fila de eventos da thread da janela.
    emit estadoAtualizado(std::move(pacote));
}
