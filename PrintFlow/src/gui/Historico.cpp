#include "gui/Historico.hpp"

#include "nucleo/Formatacao.hpp"

namespace {
const double JANELA_DA_TAXA = 10.0;
}

void Historico::registrar(const PacoteDeEstado& pacote) {
    if (pacote.idSimulacao != simulacao) {
        simulacao = pacote.idSimulacao;
        listaDeAmostras.clear();
        listaDeEventos.clear();
        utilizacoes.clear();
        perdidos = 0;
        descartados = 0;
    }

    for (const Evento& evento : pacote.eventosNovos) listaDeEventos.push_back(evento);
    while (listaDeEventos.size() > MAXIMO_DE_EVENTOS) {
        listaDeEventos.pop_front();
        descartados++;
    }
    perdidos += pacote.eventosPerdidos;
    descartados += pacote.eventosDescartados;

    if (pacote.simulacaoEncerrada) return;
    const double agora = pacote.foto.agora;
    if (!listaDeAmostras.empty() && agora <= listaDeAmostras.back().tempo) return;

    const Metricas& m = pacote.metricas;
    Amostra amostra;
    amostra.tempo = agora;
    amostra.concluidos = static_cast<double>(pacote.foto.spooler.concluidos.size());
    amostra.throughputMedio = m.throughputPorMinuto;
    amostra.fila = m.tamanhoDaFila;
    amostra.pendentes = m.pendentes;
    amostra.utilizacaoMedia = m.utilizacaoMedia;

    const Amostra* referencia = nullptr;
    for (auto it = listaDeAmostras.rbegin(); it != listaDeAmostras.rend(); ++it) {
        referencia = &*it;
        if (agora - it->tempo >= JANELA_DA_TAXA) break;
    }
    if (referencia != nullptr && agora > referencia->tempo) {
        amostra.taxaRecente = (amostra.concluidos - referencia->concluidos) / (agora - referencia->tempo) * 60.0;
    }

    listaDeAmostras.push_back(amostra);
    while (listaDeAmostras.size() > MAXIMO_DE_AMOSTRAS) listaDeAmostras.pop_front();

    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            auto& serie = utilizacoes[impressora.id];
            serie.emplace_back(agora, impressora.utilizacao);
            while (serie.size() > MAXIMO_DE_AMOSTRAS) serie.pop_front();
        }
    }
}

std::vector<Evento> Historico::eventosRecentes(size_t quantidade,
                                               const std::function<bool(const Evento&)>& condicao) const {
    std::vector<Evento> recentes;
    for (auto it = listaDeEventos.rbegin(); it != listaDeEventos.rend() && recentes.size() < quantidade; ++it) {
        if (condicao(*it)) recentes.push_back(*it);
    }
    return recentes;
}

std::vector<Evento> Historico::eventosDoTrabalho(int idTrabalho) const {
    const std::string nome = nomeDoTrabalho(idTrabalho);
    return eventosRecentes(60, [&](const Evento& evento) {
        return evento.origem == nome || evento.mensagem.starts_with(nome + " ");
    });
}

std::deque<std::pair<double, double>> Historico::utilizacaoDaImpressora(int idImpressora) const {
    const auto item = utilizacoes.find(idImpressora);
    return item == utilizacoes.end() ? std::deque<std::pair<double, double>>() : item->second;
}
