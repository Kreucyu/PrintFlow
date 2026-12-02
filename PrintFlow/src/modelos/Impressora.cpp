#include "modelos/Impressora.hpp"

#include <algorithm>
#include <utility>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"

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

Impressora::~Impressora() {
    solicitarEncerramento(MotivoInterrupcao::ENCERRAMENTO);
    aguardarTermino();
}

void Impressora::iniciar() {
    thread = std::thread(&Impressora::executar, this);
}

void Impressora::aguardarTermino() {
    std::lock_guard<std::mutex> trava(mutexDoJoin);
    if (thread.joinable()) thread.join();
}

void Impressora::executar() {
    std::unique_lock<std::mutex> trava(mutex);
    while (true) {
        cv.wait(trava, [this] { return trabalhoAtual.has_value() || estado == EstadoImpressora::ENCERRANDO; });
        if (!trabalhoAtual.has_value()) return;

        imprimirPaginas(trava);
        entregarTrabalho(trava);
    }
}

void Impressora::imprimirPaginas(std::unique_lock<std::mutex>& trava) {
    const double duracaoDaPagina = 1.0 / paginasPorSegundo;
    double prazo = relogio.agora() + duracaoDaPagina;

    while (trabalhoAtual->paginasRestantes > 0) {
        const bool interrompida = cv.wait_until(trava, relogio.instanteReal(prazo), [this] {
            return pedidoDeInterrupcao != MotivoInterrupcao::NENHUM;
        });
        if (interrompida) return;

        prazo += duracaoDaPagina;
        if (comunicacaoOk) {
            trabalhoAtual->paginasRestantes--;
            paginasImpressas++;
            monitor.contarPaginaImpressa();
        }
    }
}

void Impressora::entregarTrabalho(std::unique_lock<std::mutex>& trava) {
    TrabalhoImpressao trabalho = std::move(*trabalhoAtual);
    trabalhoAtual.reset();
    const MotivoInterrupcao motivo = std::exchange(pedidoDeInterrupcao, MotivoInterrupcao::NENHUM);
    const bool concluiu = trabalho.paginasRestantes == 0;

    tempoOcupado += relogio.agora() - inicioDoTrabalhoAtual;
    if (concluiu) trabalhosConcluidos++;
    else interrupcoes++;
    if (estado == EstadoImpressora::IMPRIMINDO) estado = EstadoImpressora::DISPONIVEL;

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
    avisarQueFicouLivre();
    trava.lock();
}

void Impressora::atribuirTrabalho(TrabalhoImpressao trabalho) {
    std::lock_guard<std::mutex> trava(mutex);
    trabalhoAtual = std::move(trabalho);
    estado = EstadoImpressora::IMPRIMINDO;
    inicioDoTrabalhoAtual = relogio.agora();
    cv.notify_one();
}

void Impressora::interromper(MotivoInterrupcao motivo) {
    if (trabalhoAtual.has_value() && pedidoDeInterrupcao == MotivoInterrupcao::NENHUM) {
        pedidoDeInterrupcao = motivo;
    }
    cv.notify_one();
}

void Impressora::solicitarEncerramento(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    estado = EstadoImpressora::ENCERRANDO;
    if (motivo == MotivoInterrupcao::NENHUM && !comunicacaoOk) {
        motivo = MotivoInterrupcao::REMOCAO_DA_IMPRESSORA;
    }
    interromper(motivo);
}

void Impressora::registrarFalha(MotivoInterrupcao motivo) {
    std::lock_guard<std::mutex> trava(mutex);
    if (estado == EstadoImpressora::ENCERRANDO) return;
    estado = EstadoImpressora::COM_FALHA;
    interromper(motivo);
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
    if (!ok && estado == EstadoImpressora::ENCERRANDO) interromper(MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
}

bool Impressora::estaDisponivel() const {
    std::lock_guard<std::mutex> trava(mutex);
    return estado == EstadoImpressora::DISPONIVEL && !trabalhoAtual.has_value();
}

FotoImpressora Impressora::foto() const {
    std::lock_guard<std::mutex> trava(mutex);
    const double agora = relogio.agora();
    const double ocupado = tempoOcupado + (trabalhoAtual.has_value() ? agora - inicioDoTrabalhoAtual : 0.0);
    const double tempoDeVida = agora - criadaEm;

    FotoImpressora foto;
    foto.id = idImpressora;
    foto.nome = nomeImpressora;
    foto.velocidade = paginasPorSegundo;
    foto.estado = estado;
    foto.comunicacaoOk = comunicacaoOk;
    foto.trabalho = trabalhoAtual;
    foto.paginasImpressas = paginasImpressas;
    foto.trabalhosConcluidos = trabalhosConcluidos;
    foto.interrupcoes = interrupcoes;
    foto.utilizacao = tempoDeVida > 0.0 ? std::min(1.0, ocupado / tempoDeVida) : 0.0;
    return foto;
}
