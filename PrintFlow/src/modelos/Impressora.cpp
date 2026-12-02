// =====================================================================================================
// ARQUIVO: Impressora.cpp
//
// A vida da thread de uma impressora, em português:
//   trava o mutex
//   repita para sempre:
//       DORME na variável de condição até "ter trabalho" ou "estar encerrando"      (Wait do monitor)
//       se acordou sem trabalho (encerrando): termina a thread
//       para cada página: DORME até o prazo da página OU até pedirem interrupção  (Wait com tempo limite)
//           se pediram interrupção: para (a página em andamento NÃO conta)
//           senão, se há comunicação: confirma a página (paginasRestantes--)
//       entrega o trabalho ao Spooler (concluído ou devolvido), SEM segurar o mutex
//
// [SO: MONITOR] Quem acorda a impressora (o Signal/notify): atribuirTrabalho (chegou trabalho) e
// interromper (remoção, falha, encerramento, perda de comunicação na remoção graciosa).
// =====================================================================================================
#include "modelos/Impressora.hpp"

#include <algorithm>
#include <utility>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"

// Construtor: só guarda os dados. A thread só nasce em iniciar().
// [C++] std::move(nome) transfere o texto para o campo sem copiar (otimização).
Impressora::Impressora(int id, std::string nome, double paginasPorSegundo, int idWorker,
                       const Relogio& relogio, Spooler& spooler, Monitoramento& monitor,
                       std::function<void()> avisarQueFicouLivre)
    : idImpressora(id),
      nomeImpressora(std::move(nome)),
      paginasPorSegundo(paginasPorSegundo),
      idDoWorker(idWorker),
      relogio(relogio),
      spooler(spooler),
      monitor(monitor),
      avisarQueFicouLivre(std::move(avisarQueFicouLivre)),
      criadaEm(relogio.agora()) {}

// Destrutor: pede para a thread sair e espera ela terminar ([SO: JOIN]). Assim a impressora nunca é
// apagada da memória com a thread dela ainda rodando.
Impressora::~Impressora() {
    solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
    aguardarTermino();
}

// [SO: THREAD] Cria a thread da impressora, que vai rodar executar().
void Impressora::iniciar() {
    thread = std::thread(&Impressora::executar, this);
}

// [SO: JOIN] Espera a thread terminar. O mutexDoJoin deixa só uma thread por vez fazer isso: se a remoção
// e o encerramento chamarem juntos, o segundo espera o primeiro e depois vê que já não há o que esperar.
void Impressora::aguardarTermino() {
    std::lock_guard<std::mutex> trava(mutexDoJoin);
    if (thread.joinable()) thread.join();
}

// -----------------------------------------------------------------------------------------------------
// executar: o corpo da thread da impressora.
// -----------------------------------------------------------------------------------------------------
void Impressora::executar() {
    // [SO: MONITOR] Entra no monitor: trava o mutex. A trava fica com a thread o tempo todo, EXCETO
    // enquanto ela dorme no cv.wait (o wait solta a trava ao dormir e a pega de volta ao acordar).
    std::unique_lock<std::mutex> trava(mutex);
    while (true) {
        // [SO: MONITOR] Wait com condição: dorme até "tenho trabalho" OU "estou encerrando".
        // [C++] cv.wait(trava, condição) ≈ em Java:  while (!condição) obj.wait();
        //                                 ≈ em C#:   while (!condição) Monitor.Wait(obj);
        //       A condição é conferida de novo a cada despertar, então um "despertar espúrio" não causa erro.
        //       NÃO é busy waiting: a thread fica realmente dormindo, sem gastar CPU.
        cv.wait(trava, [this] { return trabalhoAtual.has_value() || estado == EstadoImpressora::ENCERRANDO; });
        // Acordou sem trabalho => está encerrando: sai do laço e a thread termina.
        if (!trabalhoAtual.has_value()) return;

        imprimirPaginas(trava);    // imprime até acabar ou até ser interrompida
        entregarTrabalho(trava);   // devolve o trabalho ao Spooler
    }
}

// -----------------------------------------------------------------------------------------------------
// imprimirPaginas: imprime página por página. É aqui que está o CHECKPOINT POR PÁGINA.
// -----------------------------------------------------------------------------------------------------
void Impressora::imprimirPaginas(std::unique_lock<std::mutex>& trava) {
    const double duracaoDaPagina = 1.0 / paginasPorSegundo;   // ex.: 2 pág/s -> 0,5 s simulado por página
    double prazo = relogio.agora() + duracaoDaPagina;          // instante em que a 1ª página fica pronta

    // [C++] "trabalhoAtual->paginasRestantes": o "->" acessa o campo do valor guardado dentro do optional.
    while (trabalhoAtual->paginasRestantes > 0) {
        // [SO: MONITOR] [SO: INTERRUPÇÃO] Dorme até o PRAZO da página OU até alguém pedir interrupção.
        // wait_until devolve true se acordou porque a condição ficou verdadeira (pediram interrupção) e
        // false se o prazo chegou (a página terminou normalmente).
        // Enquanto dorme, a trava fica SOLTA: as outras threads podem consultar a impressora.
        // ≈ obj.wait(timeout) do Java / Monitor.Wait(obj, timeout) do C#.
        const bool interrompida = cv.wait_until(trava, relogio.instanteReal(prazo), [this] {
            return pedidoDeInterrupcao != MotivoInterrupcao::NENHUM;
        });
        // [SO: INTERRUPÇÃO] Interrompida no meio: a página em andamento NÃO conta (será impressa de novo).
        if (interrompida) return;

        prazo += duracaoDaPagina;   // prazo da próxima página
        // [SO: TOLERÂNCIA A FALHAS] Sem comunicação com o worker, a página não é confirmada (o sistema não
        // tem como saber se ela saiu no papel). Só com comunicação a página "passa a existir".
        if (comunicacaoOk) {
            trabalhoAtual->paginasRestantes--;     // [SO: CHECKPOINT] o progresso só avança aqui
            paginasImpressas++;
            monitor.contarPaginaImpressa();
        }
    }
}

// -----------------------------------------------------------------------------------------------------
// entregarTrabalho: devolve o trabalho ao Spooler (concluído ou interrompido).
// -----------------------------------------------------------------------------------------------------
void Impressora::entregarTrabalho(std::unique_lock<std::mutex>& trava) {
    // Tira o trabalho da impressora (move) e esvazia o "trabalhoAtual".
    TrabalhoImpressao trabalho = std::move(*trabalhoAtual);
    trabalhoAtual.reset();
    // [C++] std::exchange(x, novo) = devolve o valor antigo de x e coloca "novo" em x, numa linha só.
    //       Aqui: lê o motivo da interrupção e já "limpa" o pedido (volta para NENHUM).
    const MotivoInterrupcao motivo = std::exchange(pedidoDeInterrupcao, MotivoInterrupcao::NENHUM);
    const bool concluiu = trabalho.paginasRestantes == 0;

    tempoOcupado += relogio.agora() - inicioDoTrabalhoAtual;
    if (concluiu) trabalhosConcluidos++;
    else interrupcoes++;
    // Volta a ficar DISPONIVEL (a não ser que esteja COM_FALHA ou ENCERRANDO, que continuam como estão).
    if (estado == EstadoImpressora::IMPRIMINDO) estado = EstadoImpressora::DISPONIVEL;

    // [SO: DEADLOCK] SOLTA o mutex da impressora ANTES de chamar o Spooler e o Gerenciador. Assim a
    // impressora nunca segura a própria trava enquanto espera a trava de outro (evita espera circular).
    trava.unlock();
    if (concluiu) {
        spooler.concluirTrabalho(std::move(trabalho));          // -> CONCLUÍDO, UP(vagas)
    } else {
        monitor.registrar(TipoEvento::TRABALHO_INTERROMPIDO, "Impressora " + nomeImpressora,
                          nomeDoTrabalho(trabalho.id) + " interrompido (" + nomeDoMotivo(motivo) +
                              ") com " + std::to_string(trabalho.paginasImpressas()) + "/" +
                              std::to_string(trabalho.totalPaginas) + " páginas confirmadas");
        spooler.devolverTrabalho(std::move(trabalho), motivo);  // -> volta à fila (ou DLQ), UP(trabalhosProntos)
    }
    // [SO: MONITOR] Avisa o Gerenciador que esta impressora ficou livre (ele faz notify para o Escalonador).
    avisarQueFicouLivre();
    // Pega a trava de volta antes de voltar para o laço de executar() (que espera estar com ela).
    trava.lock();
}

// -----------------------------------------------------------------------------------------------------
// atribuirTrabalho: chamado pela thread do ESCALONADOR para entregar um trabalho.
// -----------------------------------------------------------------------------------------------------
void Impressora::atribuirTrabalho(TrabalhoImpressao trabalho) {
    // [SO: MUTEX] Região crítica: muda o estado da impressora.
    std::lock_guard<std::mutex> trava(mutex);
    trabalhoAtual = std::move(trabalho);
    estado = EstadoImpressora::IMPRIMINDO;
    inicioDoTrabalhoAtual = relogio.agora();
    // [SO: MONITOR] Signal: acorda a thread da impressora, que estava dormindo em cv.wait esperando trabalho.
    // ≈ obj.notify() (Java) / Monitor.Pulse(obj) (C#).
    cv.notify_one();
}

// [SO: INTERRUPÇÃO] Marca o pedido de interrupção e acorda a thread. Sempre chamado com o mutex JÁ travado.
// Só o PRIMEIRO motivo vale: se já havia um pedido, ele não é trocado (ex.: falha seguida de remoção
// continua contando como falha).
void Impressora::interromper(MotivoInterrupcao motivo) {
    if (trabalhoAtual.has_value() && pedidoDeInterrupcao == MotivoInterrupcao::NENHUM) {
        pedidoDeInterrupcao = motivo;
    }
    cv.notify_one();   // [SO: MONITOR] acorda a thread (no meio da página ou esperando trabalho)
}

// -----------------------------------------------------------------------------------------------------
// solicitarEncerramento: a impressora vai sair (remoção ou encerramento do sistema).
//   motivo NENHUM = remoção GRACIOSA: deixa terminar o trabalho atual e só depois sai.
//   outro motivo  = remoção imediata: interrompe o trabalho agora (ele volta para a fila).
// -----------------------------------------------------------------------------------------------------
void Impressora::solicitarEncerramento(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    estado = EstadoImpressora::ENCERRANDO;
    // Remoção graciosa com o worker sem comunicação: as páginas nunca seriam confirmadas e a impressora
    // nunca terminaria. Nesse caso a remoção vira imediata.
    if (motivo == MotivoInterrupcao::NENHUM && !comunicacaoOk) {
        motivo = MotivoInterrupcao::REMOCAO_DA_IMPRESSORA;
    }
    interromper(motivo);
}

// [SO: TOLERÂNCIA A FALHAS] Falha simulada (ex.: papel atolado) ou worker OFFLINE.
void Impressora::registrarFalha(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado == EstadoImpressora::ENCERRANDO) return;   // já está saindo: nada a fazer
    estado = EstadoImpressora::COM_FALHA;                 // não recebe trabalho até ser reparada
    interromper(motivo);                                  // o trabalho atual volta para a fila
}

// Reparo: só funciona se estiver COM_FALHA.
bool Impressora::reparar() {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado != EstadoImpressora::COM_FALHA) return false;
    estado = EstadoImpressora::DISPONIVEL;
    return true;
}

// O worker desta impressora parou (ok=false) ou voltou (ok=true) a responder.
void Impressora::definirComunicacao(bool ok) {
    std::lock_guard<std::mutex> trava(mutex);
    comunicacaoOk = ok;
    // Se estava numa remoção graciosa e perdeu a comunicação, ela nunca terminaria: vira remoção imediata.
    if (!ok && estado == EstadoImpressora::ENCERRANDO) interromper(MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
}

// Livre = DISPONIVEL e sem trabalho. Lido pelo Gerenciador (com a trava da impressora).
bool Impressora::estaDisponivel() const {
    std::lock_guard<std::mutex> trava(mutex);
    return estado == EstadoImpressora::DISPONIVEL && !trabalhoAtual.has_value();
}

// Fotografia (cópia) do estado, lida com a trava para ser consistente.
FotoImpressora Impressora::foto() const {
    std::lock_guard<std::mutex> trava(mutex);
    const double agora = relogio.agora();
    // Tempo ocupado = o acumulado + o do trabalho atual (se estiver imprimindo agora).
    const double ocupado = tempoOcupado + (trabalhoAtual.has_value() ? agora - inicioDoTrabalhoAtual : 0.0);
    const double tempoDeVida = agora - criadaEm;

    FotoImpressora foto;
    foto.id = idImpressora;
    foto.nome = nomeImpressora;
    foto.velocidade = paginasPorSegundo;
    foto.estado = estado;
    foto.comunicacaoOk = comunicacaoOk;
    foto.trabalho = trabalhoAtual;            // cópia do trabalho atual (se houver)
    foto.paginasImpressas = paginasImpressas;
    foto.trabalhosConcluidos = trabalhosConcluidos;
    foto.interrupcoes = interrupcoes;
    // Utilização = tempo ocupado / tempo de vida (limitado a 100%).
    foto.utilizacao = tempoDeVida > 0.0 ? std::min(1.0, ocupado / tempoDeVida) : 0.0;
    return foto;
}
