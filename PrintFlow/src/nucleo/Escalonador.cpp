#include "nucleo/Escalonador.hpp"

#include <optional>
#include <string>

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

// =============================================================================
// REGRAS (funções puras)
// =============================================================================
size_t Escalonador::escolherTrabalho(const std::deque<TrabalhoImpressao>& fila,
                                     PoliticaEscalonamento politica) {
    if (politica == PoliticaEscalonamento::FIFO) {
        return 0;  // FIFO: o mais antigo está sempre na frente da fila
    }
    // SJF (experimental): menos páginas restantes primeiro; empate -> o mais antigo.
    // Atenção: pode causar STARVATION de trabalhos grandes se sempre chegarem
    // trabalhos pequenos. Por isso não é a política padrão.
    size_t melhor = 0;
    for (size_t i = 1; i < fila.size(); i++) {
        if (fila[i].paginasRestantes < fila[melhor].paginasRestantes) melhor = i;
    }
    return melhor;
}

size_t Escalonador::escolherImpressora(const std::vector<OpcaoDeImpressora>& livres) {
    size_t melhor = 0;
    for (size_t i = 1; i < livres.size(); i++) {
        bool maisRapida = livres[i].velocidade > livres[melhor].velocidade;
        bool empateComIdMenor = livres[i].velocidade == livres[melhor].velocidade &&
                                livres[i].id < livres[melhor].id;
        if (maisRapida || empateComIdMenor) melhor = i;
    }
    return melhor;
}

// =============================================================================
// THREAD DO ESCALONADOR
// =============================================================================
void Escalonador::executar() {
    while (despacharUmTrabalho()) {
        // cada volta do laço despacha exatamente um trabalho
    }
}

bool Escalonador::despacharUmTrabalho() {
    // ===== PASSO 1 — DOWN(trabalhosProntos) ===================================
    // Dorme enquanto a fila estiver vazia. Não há busy waiting.
    if (!spooler.aguardarTrabalhoPronto()) return false;  // encerrando

    // ===== PASSO 2 — esperar uma impressora livre ================================
    // Se não houver nenhuma (ou todos os workers estiverem fora do ar), o
    // escalonador dorme aqui e o trabalho CONTINUA NA FILA, sem se perder.
    std::unique_lock<std::mutex> travaDoRegistro = gerenciador.aguardarImpressoraLivre();
    std::vector<Impressora*> livres = gerenciador.impressorasLivres(travaDoRegistro);
    if (livres.empty()) return false;  // só acontece no encerramento

    // ===== PASSO 3 — escolher a impressora (a mais rápida livre) ================
    std::vector<OpcaoDeImpressora> opcoes;
    for (Impressora* impressora : livres) opcoes.push_back({impressora->id(), impressora->velocidade()});
    Impressora* escolhida = livres[escolherImpressora(opcoes)];

    // ===== PASSO 4 — tirar o trabalho da fila (FIFO) ==============================
    // Ordem de travas: registro (já temos) -> fila. Nunca o contrário.
    std::optional<TrabalhoImpressao> trabalho = spooler.retirarProximoTrabalho(politica, escolhida->nome());
    if (!trabalho.has_value()) return true;  // não deveria acontecer; segue o laço

    // ===== PASSO 5 — entregar à impressora ==========================================
    monitor.registrar(TipoEvento::TRABALHO_INICIADO, nomeDoTrabalho(trabalho->id),
                      "'" + trabalho->nomeArquivo + "' despachado para a Impressora " + escolhida->nome() +
                          " (" + decimal(escolhida->velocidade()) + " pág/s, " +
                          std::to_string(livres.size()) + " livre(s)) | " +
                          std::to_string(trabalho->paginasRestantes) + " pág | esperou " +
                          segundos(trabalho->tempoDeEspera()));
    if (!escolhida->atribuirTrabalho(*trabalho)) {
        // Impossível na prática: seguramos a trava do registro desde que vimos
        // a impressora livre. Mesmo assim, por segurança, o trabalho volta à fila.
        spooler.devolverTrabalho(std::move(*trabalho), MotivoInterrupcao::NENHUM);
    }
    return true;
    // A trava do registro é solta aqui (fim do escopo de travaDoRegistro).
}
