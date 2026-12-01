#include "modelos/Impressora.hpp"

#include <algorithm>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"

Impressora::Impressora(int id, std::string nome, double paginasPorSegundo, int idWorker,
                       std::string nomeWorker, const Relogio& relogio, Spooler& spooler,
                       Monitoramento& monitor, std::function<void()> avisarQueFicouLivre)
    : idImpressora(id),
      nomeImpressora(std::move(nome)),
      paginasPorSegundo(paginasPorSegundo),
      idDoWorker(idWorker),
      nomeDoWorker(std::move(nomeWorker)),
      relogio(relogio),
      spooler(spooler),
      monitor(monitor),
      avisarQueFicouLivre(std::move(avisarQueFicouLivre)),
      criadaEm(relogio.agora()) {}

Impressora::~Impressora() {
    // Rede de segurança: normalmente o GerenciadorImpressoras já encerrou a
    // thread e fez join antes de destruir o objeto. Destruir um std::thread
    // que ainda está rodando derrubaria o programa (std::terminate).
    if (thread.joinable()) {
        solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
        thread.join();
    }
}

void Impressora::iniciar() {
    thread = std::thread(&Impressora::executar, this);
}

ResultadoDaSaida Impressora::aguardarTermino() {
    if (thread.joinable()) thread.join();
    std::lock_guard<std::mutex> trava(mutex);
    return resultadoDaSaida;
}

// =============================================================================
// CORPO DA THREAD DA IMPRESSORA
// =============================================================================
void Impressora::executar() {
    std::unique_lock<std::mutex> trava(mutex);
    while (true) {
        // ===== 1) ESPERA CONDICIONAL ==========================================
        // Dorme (sem gastar CPU) até ganhar um trabalho ou precisar encerrar.
        // É o lado "consumidor esperando" do produtor-consumidor.
        cv.wait(trava, [this] { return trabalhoAtual.has_value() || deveEncerrar; });
        if (!trabalhoAtual.has_value()) break;  // encerrando sem trabalho: fim da thread

        // ===== 2) IMPRIME PÁGINA POR PÁGINA ====================================
        const double duracaoDaPagina = 1.0 / paginasPorSegundo;  // segundos simulados
        double prazo = relogio.agora() + duracaoDaPagina;          // quando a página fica pronta

        while (trabalhoAtual->paginasRestantes > 0) {
            // Espera o tempo da página. wait_until LIBERA o mutex enquanto dorme
            // (outras threads podem mexer na impressora) e acorda antes do prazo
            // se alguém fizer um pedido de interrupção.
            bool interrompida = cv.wait_until(trava, relogio.instanteReal(prazo), [this] {
                return pedidoDeInterrupcao != MotivoInterrupcao::NENHUM;
            });
            if (interrompida) break;

            prazo += duracaoDaPagina;  // prazo absoluto: atrasos do SO não se acumulam

            if (!comunicacaoOk) continue;  // worker sem comunicação: página NÃO confirmada

            // CHECKPOINT POR PÁGINA: só agora a página passa a contar.
            trabalhoAtual->paginasRestantes--;
            paginasImpressas++;
            monitor.contarPaginaImpressa();
        }

        // ===== 3) O TRABALHO SAI DA IMPRESSORA (concluído ou interrompido) =====
        TrabalhoImpressao trabalho = std::move(*trabalhoAtual);
        trabalhoAtual.reset();
        const MotivoInterrupcao motivo = pedidoDeInterrupcao;
        pedidoDeInterrupcao = MotivoInterrupcao::NENHUM;
        const bool concluiu = (trabalho.paginasRestantes == 0);
        if (deveEncerrar) {
            // Mesmos 'concluiu' e 'motivo' que decidem o destino do trabalho logo
            // abaixo. Acontece no máximo uma vez: com deveEncerrar ligado, a
            // impressora não aceita outro trabalho.
            resultadoDaSaida.desfecho = concluiu ? DesfechoDaSaida::CONCLUIDO : DesfechoDaSaida::INTERROMPIDO;
            resultadoDaSaida.motivo = concluiu ? MotivoInterrupcao::NENHUM : motivo;
        }

        tempoOcupado += relogio.agora() - inicioDoTrabalhoAtual;
        if (concluiu) trabalhosConcluidos++;
        else interrupcoes++;

        // Só volta a DISPONIVEL se ninguém mudou o estado "de fora":
        // COM_FALHA e ENCERRANDO têm prioridade sobre o fim do trabalho.
        if (estado == EstadoImpressora::IMPRIMINDO) estado = EstadoImpressora::DISPONIVEL;
        const bool ficouLivre = (estado == EstadoImpressora::DISPONIVEL);

        // ===== 4) FORA DA REGIÃO CRÍTICA: entrega o trabalho ao Spooler ========
        // Soltamos a nossa trava ANTES de chamar outra classe. Assim esta thread
        // nunca segura duas travas ao mesmo tempo (prevenção de deadlock).
        trava.unlock();
        if (concluiu) {
            spooler.concluirTrabalho(std::move(trabalho));
        } else {
            monitor.registrar(TipoEvento::TRABALHO_INTERROMPIDO, "Impressora " + nomeImpressora,
                              nomeDoTrabalho(trabalho.id) + " interrompido (" + nomeDoMotivo(motivo) +
                                  ") com " + std::to_string(trabalho.paginasImpressas()) + "/" +
                                  std::to_string(trabalho.totalPaginas) + " páginas confirmadas");
            spooler.devolverTrabalho(std::move(trabalho), motivo);
        }
        if (ficouLivre) avisarQueFicouLivre();  // acorda o Escalonador
        trava.lock();
        // Volta ao início: espera o próximo trabalho (ou o encerramento).
    }
}

// =============================================================================
// Comandos chamados por OUTRAS threads
// =============================================================================
bool Impressora::atribuirTrabalho(TrabalhoImpressao& trabalho) {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado != EstadoImpressora::DISPONIVEL || trabalhoAtual.has_value() || deveEncerrar) {
        return false;  // o trabalho continua com quem chamou
    }
    trabalhoAtual = std::move(trabalho);
    estado = EstadoImpressora::IMPRIMINDO;
    inicioDoTrabalhoAtual = relogio.agora();
    cv.notify_one();  // acorda a thread da impressora
    return true;
}

void Impressora::solicitarEncerramento(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    deveEncerrar = true;
    estado = EstadoImpressora::ENCERRANDO;
    // Sem comunicação com o worker nenhuma página é confirmada, então uma
    // remoção graciosa nunca terminaria: nesse caso ela vira imediata.
    if (motivo == MotivoInterrupcao::NENHUM && !comunicacaoOk) {
        motivo = MotivoInterrupcao::REMOCAO_DA_IMPRESSORA;
    }
    // O primeiro motivo vale: se uma falha acabou de acontecer e a thread ainda
    // não reagiu, a remoção/encerramento não pode apagá-la (ela conta para a DLQ).
    if (trabalhoAtual.has_value() && motivo != MotivoInterrupcao::NENHUM &&
        pedidoDeInterrupcao == MotivoInterrupcao::NENHUM) {
        pedidoDeInterrupcao = motivo;  // "sinal de interrupção"
    }
    cv.notify_one();
}

void Impressora::registrarFalha(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado == EstadoImpressora::ENCERRANDO) return;  // já está saindo
    estado = EstadoImpressora::COM_FALHA;
    if (trabalhoAtual.has_value()) pedidoDeInterrupcao = motivo;
    cv.notify_one();
}

bool Impressora::reparar() {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado != EstadoImpressora::COM_FALHA) return false;
    estado = EstadoImpressora::DISPONIVEL;
    return true;
}

void Impressora::definirComunicacao(bool ok) {
    std::lock_guard<std::mutex> trava(mutex);
    comunicacaoOk = ok;
}

// =============================================================================
// Consultas
// =============================================================================
bool Impressora::estaDisponivel() const {
    std::lock_guard<std::mutex> trava(mutex);
    return estado == EstadoImpressora::DISPONIVEL && !trabalhoAtual.has_value() && !deveEncerrar;
}

FotoImpressora Impressora::foto() const {
    std::lock_guard<std::mutex> trava(mutex);
    FotoImpressora foto;
    foto.id = idImpressora;
    foto.nome = nomeImpressora;
    foto.velocidade = paginasPorSegundo;
    foto.idWorker = idDoWorker;
    foto.nomeWorker = nomeDoWorker;
    foto.estado = estado;
    foto.comunicacaoOk = comunicacaoOk;
    foto.trabalho = trabalhoAtual;
    foto.paginasImpressas = paginasImpressas;
    foto.trabalhosConcluidos = trabalhosConcluidos;
    foto.interrupcoes = interrupcoes;

    double agora = relogio.agora();
    double ocupado = tempoOcupado + (trabalhoAtual.has_value() ? agora - inicioDoTrabalhoAtual : 0.0);
    double tempoDeVida = agora - criadaEm;
    foto.utilizacao = tempoDeVida > 0.0 ? std::min(1.0, ocupado / tempoDeVida) : 0.0;
    return foto;
}
