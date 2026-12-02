// =====================================================================================================
// ARQUIVO: Historico.cpp
//
// O QUE É: a implementação do Historico (ver Historico.hpp). Roda só na thread da janela.
//
// CONCEITOS DE SO: [SO: OBSERVABILIDADE] (amostras para os gráficos), buffers limitados.
// =====================================================================================================
#include "gui/Historico.hpp"

#include "nucleo/Formatacao.hpp"

// [C++] "namespace { ... }" sem nome = o que está dentro só é visível NESTE arquivo (≈ private static).
namespace {
const double JANELA_DA_TAXA = 10.0;   // a "taxa recente" olha para os últimos 10 s simulados
}

void Historico::registrar(const PacoteDeEstado& pacote) {
    // Simulação nova? Começa o histórico do zero.
    if (pacote.idSimulacao != simulacao) {
        simulacao = pacote.idSimulacao;
        listaDeAmostras.clear();
        listaDeEventos.clear();
        utilizacoes.clear();
        perdidos = 0;
        descartados = 0;
    }

    // 1) Eventos: junta os novos e, se passar do limite, tira os mais antigos da frente da fila.
    for (const Evento& evento : pacote.eventosNovos) listaDeEventos.push_back(evento);
    while (listaDeEventos.size() > MAXIMO_DE_EVENTOS) {
        listaDeEventos.pop_front();
        descartados++;
    }
    perdidos += pacote.eventosPerdidos;
    descartados += pacote.eventosDescartados;

    // 2) Amostra para os gráficos. Não cria amostra se a simulação já acabou ou se o relógio simulado
    //    não andou desde a última (evita dois pontos no mesmo instante).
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

    // Taxa recente: procura, de trás para frente, a amostra de uns 10 s atrás e calcula
    // (concluídos agora - concluídos naquela hora) / (tempo decorrido), convertido para "por minuto".
    // [C++] rbegin()/rend() = percorre a lista do FIM para o COMEÇO. "it" é um iterador (≈ Iterator);
    //       "*it" é o elemento e "&*it" é o endereço do elemento (um ponteiro para ele).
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

    // 3) Utilização de cada impressora (um ponto por impressora).
    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            // [C++] utilizacoes[id] busca a série; se não existir, CRIA uma vazia (diferente do Java).
            auto& serie = utilizacoes[impressora.id];
            serie.emplace_back(agora, impressora.utilizacao);   // emplace_back = cria o par já no fim da lista
            while (serie.size() > MAXIMO_DE_AMOSTRAS) serie.pop_front();
        }
    }
}

// Percorre do mais novo para o mais antigo até juntar "quantidade" eventos que passem no filtro.
std::vector<Evento> Historico::eventosRecentes(size_t quantidade,
                                               const std::function<bool(const Evento&)>& condicao) const {
    std::vector<Evento> recentes;
    for (auto it = listaDeEventos.rbegin(); it != listaDeEventos.rend() && recentes.size() < quantidade; ++it) {
        if (condicao(*it)) recentes.push_back(*it);
    }
    return recentes;
}

// Os eventos de um trabalho: os que vieram dele ou cuja mensagem começa com o nome dele (ex.: "J7 ").
std::vector<Evento> Historico::eventosDoTrabalho(int idTrabalho) const {
    const std::string nome = nomeDoTrabalho(idTrabalho);
    return eventosRecentes(60, [&](const Evento& evento) {
        return evento.origem == nome || evento.mensagem.starts_with(nome + " ");
    });
}

std::deque<std::pair<double, double>> Historico::utilizacaoDaImpressora(int idImpressora) const {
    // [C++] find devolve um iterador; "== end()" significa "não achou" (≈ containsKey == false).
    const auto item = utilizacoes.find(idImpressora);
    return item == utilizacoes.end() ? std::deque<std::pair<double, double>>() : item->second;
}
