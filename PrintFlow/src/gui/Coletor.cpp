#include "gui/Coletor.hpp"

#include <QTimer>

Coletor::Coletor(int intervalo, std::atomic<bool>& ocupada) : intervaloMs(intervalo), guiOcupada(ocupada) {}

void Coletor::iniciar() {
    // Criado aqui (e não no construtor) para que o timer pertença à thread do
    // Coletor: os disparos acontecem nesta thread, não na da GUI.
    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Coletor::coletar);
    timer->start(intervaloMs);
}

void Coletor::definirSimulacao(SimulacaoPtr nova) {
    // A simulação anterior é solta aqui. Ela já foi ENCERRADA pelo Executor,
    // então, se esta for a última referência, a destruição é imediata.
    simulacao = std::move(nova);
    ultimaSequencia = 0;  // cada simulação tem o seu próprio Monitoramento (começa em 1)
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;
    coletar();  // mostra a nova simulação imediatamente
}

void Coletor::parar() {
    if (timer != nullptr) timer->stop();
    simulacao.reset();
    emit parado();
}

void Coletor::coletar() {
    if (!simulacao) return;

    // ----- Eventos novos (sempre buscados, mesmo se a GUI estiver ocupada) ------
    std::vector<Evento> novos = simulacao->sistema.monitoramento().eventosDesde(ultimaSequencia);
    if (!novos.empty()) {
        long long esperado = ultimaSequencia + 1;
        if (novos.front().sequencia > esperado) perdidosAcumulados += novos.front().sequencia - esperado;
        ultimaSequencia = novos.back().sequencia;
        for (Evento& evento : novos) eventosAcumulados.push_back(std::move(evento));
        if (eventosAcumulados.size() > MAXIMO_DE_EVENTOS_ACUMULADOS) {
            size_t excesso = eventosAcumulados.size() - MAXIMO_DE_EVENTOS_ACUMULADOS;
            eventosAcumulados.erase(eventosAcumulados.begin(), eventosAcumulados.begin() + static_cast<long long>(excesso));
            descartadosAcumulados += static_cast<long long>(excesso);
        }
    }

    // ----- Backpressure: a GUI ainda não terminou o pacote anterior --------------
    if (guiOcupada.load()) return;

    // ----- Monta o pacote (só cópias) -------------------------------------------------
    auto pacote = std::make_shared<PacoteDeEstado>();
    pacote->idSimulacao = simulacao->id;
    pacote->configuracao = simulacao->configuracao;
    pacote->simulacaoEncerrada = simulacao->encerrada.load();
    pacote->foto = simulacao->sistema.foto(0);
    pacote->metricas = calcularMetricas(pacote->foto);
    pacote->eventosNovos = std::move(eventosAcumulados);
    pacote->eventosPerdidos = perdidosAcumulados;
    pacote->eventosDescartados = descartadosAcumulados;
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;

    guiOcupada.store(true);  // a GUI devolve para false quando terminar de desenhar
    emit estadoAtualizado(std::move(pacote));
}
