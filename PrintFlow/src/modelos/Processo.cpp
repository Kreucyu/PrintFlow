#include "modelos/Processo.hpp"

#include <optional>

#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Formatacao.hpp"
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
    cv.notify_all();  // acorda o processo se ele estiver "trabalhando" entre envios
}

void Processo::aguardarTermino() {
    if (thread.joinable()) thread.join();
}

// =============================================================================
// CORPO DA THREAD DO PROCESSO (o produtor)
// =============================================================================
void Processo::executar() {
    {
        std::lock_guard<std::mutex> trava(mutex);
        estado = EstadoProcesso::EXECUTANDO;
    }

    for (const PedidoDeImpressao& pedido : pedidos) {
        // Simula o processo "fazendo outra coisa" antes de pedir a impressão.
        // Usamos wait_for (e não sleep) para que o cancelamento o acorde na hora.
        {
            std::unique_lock<std::mutex> trava(mutex);
            if (pedido.intervaloAntes > 0.0) {
                cv.wait_for(trava, relogio.paraDuracaoReal(pedido.intervaloAntes), [this] { return cancelado; });
            }
            if (cancelado) break;
        }

        // Entrega ao spool. Normalmente volta na hora; só bloqueia se o spool
        // estiver cheio (backpressure), e mesmo assim por tempo limitado.
        std::optional<int> idTrabalho =
            spooler.enviarTrabalho(idProcesso, nomeProcesso, pedido.arquivo, pedido.paginas);

        std::lock_guard<std::mutex> trava(mutex);
        if (idTrabalho.has_value()) enviados++;
        else rejeitados++;
    }

    int totalEnviados = 0;
    int totalRejeitados = 0;
    {
        std::lock_guard<std::mutex> trava(mutex);
        estado = EstadoProcesso::ENCERRADO;
        totalEnviados = enviados;
        totalRejeitados = rejeitados;
    }
    monitor.registrar(TipoEvento::PROCESSO_ENCERRADO, nomeProcesso,
                      "terminou: " + std::to_string(totalEnviados) + " enviado(s), " +
                          std::to_string(totalRejeitados) + " rejeitado(s)");
}

FotoProcesso Processo::foto() const {
    std::lock_guard<std::mutex> trava(mutex);
    FotoProcesso foto;
    foto.id = idProcesso;
    foto.nome = nomeProcesso;
    foto.estado = estado;
    foto.pedidos = static_cast<int>(pedidos.size());
    foto.enviados = enviados;
    foto.rejeitados = rejeitados;
    return foto;
}
