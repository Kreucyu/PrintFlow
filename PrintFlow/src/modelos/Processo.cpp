// =====================================================================================================
// ARQUIVO: Processo.cpp
//
// A thread de um processo, em português:
//   para cada pedido:
//       espera o intervalo do pedido (ou para, se foi cancelado)
//       envia o arquivo ao spool  ->  [SO: SEMÁFORO] DOWN(vagas) lá dentro; pode BLOQUEAR se o spool estiver cheio
//       conta como enviado ou rejeitado
//   termina
// =====================================================================================================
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

// Destrutor: cancela e espera a thread terminar ([SO: JOIN]).
Processo::~Processo() {
    cancelar();
    aguardarTermino();
}

void Processo::iniciar() {
    monitor.registrar(TipoEvento::PROCESSO_CRIADO, nomeProcesso,
                      "processo #" + std::to_string(idProcesso) + " criado com " +
                          std::to_string(pedidos.size()) + " pedido(s) de impressão");
    // [SO: THREAD] Nasce a thread do processo (o "fork" do nosso simulador).
    thread = std::thread(&Processo::executar, this);
}

void Processo::cancelar() {
    {
        // [SO: MUTEX] Muda a flag com a trava (a mesma usada na espera entre pedidos).
        std::lock_guard<std::mutex> trava(mutex);
        cancelado = true;
    }
    // [SO: MONITOR] Signal: acorda a thread se ela estiver esperando o intervalo de um pedido.
    cv.notify_all();
}

// [SO: JOIN] Espera a thread do processo terminar (o "join" do fork/join).
void Processo::aguardarTermino() {
    if (thread.joinable()) thread.join();
}

// -----------------------------------------------------------------------------------------------------
// executar: o corpo da thread. É aqui que o processo PRODUZ trabalhos para o spool.
// -----------------------------------------------------------------------------------------------------
void Processo::executar() {
    estado = EstadoProcesso::EXECUTANDO;   // escrita atômica
    // [C++] "for (const X& x : lista)" ≈ "for (X x : lista)" (Java) / "foreach (var x in lista)" (C#).
    for (const PedidoDeImpressao& pedido : pedidos) {
        if (!esperarIntervalo(pedido.intervaloAntes)) break;   // cancelado: para de enviar
        // [SO: PRODUTOR-CONSUMIDOR] Produz um trabalho. Se o spool estiver cheio, esta chamada BLOQUEIA a
        // thread do processo (DOWN(vagas) dentro do Spooler) até abrir vaga ou desistir.
        // [C++] Um std::optional "vale true" no if quando tem valor (aqui: quando o spool aceitou).
        if (spooler.enviarTrabalho(idProcesso, nomeProcesso, pedido.arquivo, pedido.paginas)) enviados++;
        else rejeitados++;
    }
    estado = EstadoProcesso::ENCERRADO;
    monitor.registrar(TipoEvento::PROCESSO_ENCERRADO, nomeProcesso,
                      "terminou: " + std::to_string(enviados) + " enviado(s), " +
                          std::to_string(rejeitados) + " rejeitado(s)");
}

// Espera o intervalo antes de um pedido. Devolve false se o processo foi cancelado.
bool Processo::esperarIntervalo(double segundosSimulados) {
    std::unique_lock<std::mutex> trava(mutex);
    // [SO: MONITOR] Dorme pelo intervalo OU até "cancelado" ficar true (o que vier primeiro).
    // Isso não é busy waiting: a thread fica parada sem usar CPU.
    cv.wait_for(trava, relogio.paraDuracaoReal(segundosSimulados), [this] { return cancelado; });
    return !cancelado;
}

// Fotografia do processo. Não precisa de trava porque os campos lidos são atômicos ou constantes.
FotoProcesso Processo::foto() const {
    FotoProcesso foto;
    foto.id = idProcesso;
    foto.nome = nomeProcesso;
    foto.estado = estado;          // leitura atômica
    foto.pedidos = static_cast<int>(pedidos.size());
    foto.enviados = enviados;      // leitura atômica
    foto.rejeitados = rejeitados;  // leitura atômica
    return foto;
}
