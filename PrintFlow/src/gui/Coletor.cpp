#include "gui/Coletor.hpp"

#include <QTimer>

Coletor::Coletor(int intervalo, std::atomic<bool>& ocupada) : intervaloMs(intervalo), guiOcupada(ocupada) {}

void Coletor::iniciar() {
    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Coletor::coletar);
    timer->start(intervaloMs);
}

void Coletor::definirSimulacao(SimulacaoPtr nova) {
    simulacao = std::move(nova);
    ultimaSequencia = 0;
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;
    coletar();
}

void Coletor::parar() {
    if (timer != nullptr) timer->stop();
    simulacao.reset();
    emit parado();
}

void Coletor::coletar() {
    if (!simulacao) return;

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

    if (guiOcupada) return;

    auto pacote = std::make_shared<PacoteDeEstado>();
    pacote->idSimulacao = simulacao->id;
    pacote->configuracao = simulacao->sistema.configuracao();
    pacote->simulacaoEncerrada = simulacao->encerrada;
    pacote->foto = simulacao->sistema.foto(0);
    pacote->metricas = calcularMetricas(pacote->foto);
    pacote->eventosNovos = std::move(eventosAcumulados);
    pacote->eventosPerdidos = perdidosAcumulados;
    pacote->eventosDescartados = descartadosAcumulados;
    eventosAcumulados.clear();
    perdidosAcumulados = 0;
    descartadosAcumulados = 0;

    guiOcupada = true;
    emit estadoAtualizado(std::move(pacote));
}
