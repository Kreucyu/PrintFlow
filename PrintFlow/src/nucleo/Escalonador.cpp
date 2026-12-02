// =====================================================================================================
// ARQUIVO: Escalonador.cpp
//
// O laço do escalonador, em português:
//   enquanto houver trabalho na fila (DOWN no semáforo trabalhosProntos):
//       espere existir impressora livre (variável de condição, SEGURANDO a trava do registro)
//       escolha a impressora mais rápida
//       tire o próximo trabalho da fila (FIFO)
//       entregue o trabalho para a impressora (ela acorda e começa a imprimir)
//
// [SO: DEADLOCK] Ordem das travas aqui: mutexRegistro -> mutexFila -> mutex da impressora. Essa ordem é
// sempre a mesma no sistema inteiro, então não existe "espera circular" (uma das 4 condições do deadlock).
// =====================================================================================================
#include "nucleo/Escalonador.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "modelos/Impressora.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"
#include "nucleo/Spooler.hpp"

// Construtor: só guarda as referências. A thread ainda NÃO é criada aqui (só em iniciar()).
Escalonador::Escalonador(Spooler& spooler, GerenciadorImpressoras& gerenciador, Monitoramento& monitor,
                         PoliticaEscalonamento politica)
    : spooler(spooler), gerenciador(gerenciador), monitor(monitor), politica(politica) {}

// Destrutor: garante que a thread terminou antes de o objeto sumir da memória.
// [SO: JOIN] Em C++, destruir um std::thread que ainda está "ativo" (sem join) derruba o programa;
// por isso todo objeto que tem thread faz join no destrutor.
Escalonador::~Escalonador() {
    aguardarTermino();
}

// [SO: THREAD] Cria a thread do escalonador. Ela começa a rodar o método executar() deste objeto.
// [C++] "std::thread(&Escalonador::executar, this)" ≈ "new Thread(this::executar).start()" (Java) ou
//       "new Thread(Executar).Start()" (C#). A thread começa a rodar no momento em que é criada.
void Escalonador::iniciar() {
    thread = std::thread(&Escalonador::executar, this);
}

// [SO: JOIN] Espera a thread terminar. "joinable()" = a thread existe e ainda não sofreu join.
void Escalonador::aguardarTermino() {
    if (thread.joinable()) thread.join();
}

// [SO: ESCALONAMENTO] Escolhe QUAL trabalho da fila sai.
size_t Escalonador::escolherTrabalho(const std::deque<TrabalhoImpressao>& fila,
                                     PoliticaEscalonamento politica) {
    // FIFO (First In, First Out): sempre o primeiro da fila. A fila já está em ordem de chegada.
    if (politica == PoliticaEscalonamento::FIFO) return 0;

    // SJF experimental: o trabalho com MENOS páginas restantes.
    // [C++] std::min_element ≈ stream().min(comparador) (Java) / MinBy (C#). A lambda diz quando "a < b".
    const auto menor = std::min_element(fila.begin(), fila.end(),
                                        [](const TrabalhoImpressao& a, const TrabalhoImpressao& b) {
                                            return a.paginasRestantes < b.paginasRestantes;
                                        });
    // "menor - fila.begin()" = a POSIÇÃO (índice) do elemento encontrado.
    return static_cast<size_t>(menor - fila.begin());
}

// [SO: ESCALONAMENTO] Escolhe QUAL impressora livre recebe o trabalho: a mais rápida; se empatar, a de
// menor id (assim a decisão é sempre a mesma para a mesma situação, o que facilita testar).
// Note: esta regra escolhe entre IMPRESSORAS, nunca muda a ordem dos TRABALHOS (que continua FIFO).
size_t Escalonador::escolherImpressora(const std::vector<OpcaoDeImpressora>& livres) {
    const auto melhor = std::min_element(livres.begin(), livres.end(),
                                         [](const OpcaoDeImpressora& a, const OpcaoDeImpressora& b) {
                                             if (a.velocidade != b.velocidade) return a.velocidade > b.velocidade;
                                             return a.id < b.id;
                                         });
    return static_cast<size_t>(melhor - livres.begin());
}

// -----------------------------------------------------------------------------------------------------
// executar: o corpo da thread do escalonador.
// -----------------------------------------------------------------------------------------------------
void Escalonador::executar() {
    // [SO: SEMÁFORO] [SO: PRODUTOR-CONSUMIDOR] DOWN(trabalhosProntos): dorme até existir trabalho na fila.
    // Devolve false quando o sistema está encerrando -> sai do laço e a thread termina.
    while (spooler.aguardarTrabalhoPronto()) {
        // [SO: MONITOR] Espera existir impressora livre. Esta chamada devolve a lista de livres JUNTO com a
        // trava do registro (mutexRegistro) ainda TRAVADA: enquanto "livres" existir, ninguém consegue
        // remover essas impressoras. A trava é solta sozinha no fim desta volta do laço (RAII).
        const ImpressorasLivres livres = gerenciador.aguardarImpressorasLivres();
        // Lista vazia só acontece no encerramento: a thread termina.
        if (livres.lista.empty()) return;

        // Monta as opções (id e velocidade) e escolhe a impressora.
        std::vector<OpcaoDeImpressora> opcoes;
        // [C++] "Impressora*" é um PONTEIRO (o endereço de uma impressora). "impressora->id()" chama o
        //       método pelo ponteiro (em Java/C# seria só "impressora.id()"; lá tudo já é referência).
        for (const Impressora* impressora : livres.lista) {
            opcoes.push_back({impressora->id(), impressora->velocidade()});
        }
        Impressora* escolhida = livres.lista[escolherImpressora(opcoes)];
        // [SO: MUTEX] Tira o trabalho da fila (trava mutexFila lá dentro; aqui já seguramos mutexRegistro:
        // ordem registro -> fila, sempre a mesma).
        TrabalhoImpressao trabalho = spooler.retirarProximoTrabalho(politica, escolhida->nome());

        monitor.registrar(TipoEvento::TRABALHO_INICIADO, nomeDoTrabalho(trabalho.id),
                          "'" + trabalho.nomeArquivo + "' despachado para a Impressora " + escolhida->nome() +
                              " (" + decimal(escolhida->velocidade()) + " pág/s, " +
                              std::to_string(livres.lista.size()) + " livre(s)) | " +
                              std::to_string(trabalho.paginasRestantes) + " pág | esperou " +
                              segundos(trabalho.tempoDeEspera()));
        // [SO: MONITOR] Entrega o trabalho: a impressora guarda o trabalho e faz notify na variável de
        // condição dela, acordando a thread da impressora, que começa a imprimir.
        escolhida->atribuirTrabalho(std::move(trabalho));
    }
}
