#include "modelos/Processo.hpp"

#include <utility>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"

Processo::Processo(int id, std::string nome, std::vector<PedidoDeImpressao> pedidos,
                   Spooler& spooler, const Relogio& relogio, Monitoramento& monitor)
    : idProcesso(id),
      nomeProcesso(std::move(nome)),
      pedidos(std::move(pedidos)),
      spooler(spooler),
      relogio(relogio),
      monitor(monitor) {}

Processo::~Processo() {
    cancelar();
    aguardarTermino();
}

void Processo::iniciar() {
    monitor.registrar(TipoEvento::PROCESSO_CRIADO, nomeProcesso,
                      "processo #" + std::to_string(idProcesso) + " criado com " +
                          std::to_string(pedidos.size()) + " pedido(s) de impressão");
    thread = std::thread(&Processo::executar, this);
}

void Processo::cancelar() {
    {
        std::lock_guard<std::mutex> trava(mutex);
        cancelado = true;
    }
    cv.notify_all();
}

void Processo::aguardarTermino() {
    if (thread.joinable()) thread.join();
}

void Processo::executar() {
    estado = EstadoProcesso::EXECUTANDO;
    for (const PedidoDeImpressao& pedido : pedidos) {
        if (!esperarIntervalo(pedido.intervaloAntes)) break;
        if (spooler.enviarTrabalho(idProcesso, nomeProcesso, pedido.arquivo, pedido.paginas)) enviados++;
        else rejeitados++;
    }
    estado = EstadoProcesso::ENCERRADO;
    monitor.registrar(TipoEvento::PROCESSO_ENCERRADO, nomeProcesso,
                      "terminou: " + std::to_string(enviados) + " enviado(s), " +
                          std::to_string(rejeitados) + " rejeitado(s)");
}

bool Processo::esperarIntervalo(double segundosSimulados) {
    std::unique_lock<std::mutex> trava(mutex);
    cv.wait_for(trava, relogio.paraDuracaoReal(segundosSimulados), [this] { return cancelado; });
    return !cancelado;
}

FotoProcesso Processo::foto() const {
    FotoProcesso foto;
    foto.id = idProcesso;
    foto.nome = nomeProcesso;
    foto.estado = estado;
    foto.pedidos = static_cast<int>(pedidos.size());
    foto.enviados = enviados;
    foto.rejeitados = rejeitados;
    return foto;
}
