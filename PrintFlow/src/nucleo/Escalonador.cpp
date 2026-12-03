#include "nucleo/Escalonador.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "modelos/Impressora.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"
#include "nucleo/Spooler.hpp"

Escalonador::Escalonador(Spooler& spooler, GerenciadorImpressoras& gerenciador, Monitoramento& monitor,
                         PoliticaEscalonamento politica)
    : spooler(spooler), gerenciador(gerenciador), monitor(monitor), politica(politica) {}

Escalonador::~Escalonador() {
    aguardarTermino();
}

void Escalonador::iniciar() {
    thread = std::thread(&Escalonador::executar, this);
}

void Escalonador::aguardarTermino() {
    if (thread.joinable()) thread.join();
}

size_t Escalonador::escolherTrabalho(const std::deque<TrabalhoImpressao>& fila,
                                     PoliticaEscalonamento politica) {
    if (politica == PoliticaEscalonamento::FIFO) return 0;

    const auto menor = std::min_element(fila.begin(), fila.end(),
                                        [](const TrabalhoImpressao& a, const TrabalhoImpressao& b) {
                                            return a.paginasRestantes < b.paginasRestantes;
                                        });
    return static_cast<size_t>(menor - fila.begin());
}

size_t Escalonador::escolherImpressora(const std::vector<OpcaoDeImpressora>& livres) {
    const auto melhor = std::min_element(livres.begin(), livres.end(),
                                         [](const OpcaoDeImpressora& a, const OpcaoDeImpressora& b) {
                                             if (a.velocidade != b.velocidade) return a.velocidade > b.velocidade;
                                             return a.id < b.id;
                                         });
    return static_cast<size_t>(melhor - livres.begin());
}

void Escalonador::executar() {
    while (spooler.aguardarTrabalhoPronto()) {
        const ImpressorasLivres livres = gerenciador.aguardarImpressorasLivres();
        if (livres.lista.empty()) return;

        std::vector<OpcaoDeImpressora> opcoes;
        for (const Impressora* impressora : livres.lista) {
            opcoes.push_back({impressora->id(), impressora->velocidade()});
        }
        Impressora* escolhida = livres.lista[escolherImpressora(opcoes)];
        TrabalhoImpressao trabalho = spooler.retirarProximoTrabalho(politica, escolhida->nome());

        monitor.registrar(TipoEvento::TRABALHO_INICIADO, nomeDoTrabalho(trabalho.id),
                          "'" + trabalho.nomeArquivo + "' despachado para a Impressora " + escolhida->nome() +
                              " (" + decimal(escolhida->velocidade()) + " pág/s, " +
                              std::to_string(livres.lista.size()) + " livre(s)) | " +
                              std::to_string(trabalho.paginasRestantes) + " pág | esperou " +
                              segundos(trabalho.tempoDeEspera()));
        escolhida->atribuirTrabalho(std::move(trabalho));
    }
}
