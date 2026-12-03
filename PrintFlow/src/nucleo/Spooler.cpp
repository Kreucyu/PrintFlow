#include "nucleo/Spooler.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <utility>

#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"

namespace {
constexpr std::chrono::milliseconds INTERVALO_DE_VERIFICACAO{50};
const std::string SISTEMA_ENCERRANDO = "o sistema está sendo encerrado";
}

Spooler::Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor)
    : config(config),
      relogio(relogio),
      monitor(monitor),
      vagas(config.capacidadeDoSpool),
      trabalhosProntos(0) {}

std::optional<int> Spooler::enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                           const std::string& nomeArquivo, int paginas) {
    if (paginas <= 0) return std::nullopt;

    const auto rejeitar = [&](const std::string& motivo) -> std::optional<int> {
        monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                          "'" + nomeArquivo + "' rejeitado: " + motivo);
        return std::nullopt;
    };

    if (!vagas.try_acquire()) {
        monitor.registrar(TipoEvento::FILA_CHEIA, nomeProcesso,
                          "spool cheio (" + std::to_string(config.capacidadeDoSpool) +
                              " trabalhos): '" + nomeArquivo + "' aguardando vaga");
        if (!esperarVaga()) {
            return rejeitar(encerrando ? SISTEMA_ENCERRANDO
                                       : "nenhuma vaga abriu em " + segundos(config.esperaMaximaPorVaga));
        }
    }

    std::unique_lock<std::mutex> trava(mutexFila);
    if (encerrando) {
        trava.unlock();
        vagas.release();
        return rejeitar(SISTEMA_ENCERRANDO);
    }

    TrabalhoImpressao novo;
    novo.id = proximoId++;
    novo.idProcesso = idProcesso;
    novo.nomeProcesso = nomeProcesso;
    novo.nomeArquivo = nomeArquivo;
    novo.totalPaginas = paginas;
    novo.paginasRestantes = paginas;
    novo.chegada = relogio.agora();

    const int id = novo.id;
    ocupacao++;
    inserirNaFila(std::move(novo));
    const size_t posicao = fila.size();
    trava.unlock();

    monitor.registrar(TipoEvento::TRABALHO_RECEBIDO, nomeDoTrabalho(id),
                      "'" + nomeArquivo + "' (" + std::to_string(paginas) + " pág) de " +
                          nomeProcesso + " entrou na fila (posição " + std::to_string(posicao) + ")");
    trabalhosProntos.release();
    return id;
}

bool Spooler::esperarVaga() {
    const auto limite = std::chrono::steady_clock::now() + relogio.paraDuracaoReal(config.esperaMaximaPorVaga);
    while (!encerrando && std::chrono::steady_clock::now() < limite) {
        const auto proximaVerificacao = std::chrono::steady_clock::now() + INTERVALO_DE_VERIFICACAO;
        if (vagas.try_acquire_until(std::min(limite, proximaVerificacao))) return true;
    }
    return false;
}

void Spooler::inserirNaFila(TrabalhoImpressao trabalho) {
    trabalho.estado = EstadoTrabalho::PRONTO;
    trabalho.entrouNaFilaEm = relogio.agora();

    const auto posicao = std::find_if(fila.begin(), fila.end(), [&](const TrabalhoImpressao& outro) {
        return outro.id > trabalho.id;
    });
    fila.insert(posicao, std::move(trabalho));

    picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
    picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
}

bool Spooler::aguardarTrabalhoPronto() {
    trabalhosProntos.acquire();
    return !encerrando;
}

TrabalhoImpressao Spooler::retirarProximoTrabalho(PoliticaEscalonamento politica,
                                                  const std::string& nomeImpressora) {
    std::lock_guard<std::mutex> trava(mutexFila);
    const auto escolhido = fila.begin() + static_cast<std::ptrdiff_t>(Escalonador::escolherTrabalho(fila, politica));
    TrabalhoImpressao trabalho = std::move(*escolhido);
    fila.erase(escolhido);

    const double agora = relogio.agora();
    trabalho.esperaAcumulada += agora - trabalho.entrouNaFilaEm;
    if (trabalho.inicio < 0) trabalho.inicio = agora;
    trabalho.estado = EstadoTrabalho::IMPRIMINDO;
    trabalho.impressora = nomeImpressora;
    return trabalho;
}

void Spooler::concluirTrabalho(TrabalhoImpressao trabalho) {
    trabalho.estado = EstadoTrabalho::CONCLUIDO;
    trabalho.fim = relogio.agora();
    const std::string mensagem = "'" + trabalho.nomeArquivo + "' concluído na " + trabalho.impressora +
                                 " | espera " + segundos(trabalho.tempoDeEspera()) +
                                 " | retorno " + segundos(trabalho.tempoDeRetorno());
    sairDoSpool(std::move(trabalho), concluidos, TipoEvento::TRABALHO_CONCLUIDO, mensagem);
}

void Spooler::devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo) {
    trabalho.interrupcoes++;
    if (contaComoFalha(motivo)) {
        trabalho.falhas++;
        if (config.limiteDeFalhas > 0 && trabalho.falhas >= config.limiteDeFalhas) {
            enviarParaDLQ(std::move(trabalho), motivo);
            return;
        }
    }

    const std::string nome = nomeDoTrabalho(trabalho.id);
    const std::string mensagem = "voltou para a fila com " + std::to_string(trabalho.paginasRestantes) +
                                 " de " + std::to_string(trabalho.totalPaginas) +
                                 " páginas restantes (motivo: " + nomeDoMotivo(motivo) + ")";
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        inserirNaFila(std::move(trabalho));
    }
    monitor.registrar(TipoEvento::TRABALHO_DEVOLVIDO, nome, mensagem);
    trabalhosProntos.release();
}

void Spooler::enviarParaDLQ(TrabalhoImpressao trabalho, MotivoInterrupcao motivo) {
    trabalho.estado = EstadoTrabalho::FALHOU;
    trabalho.entrouNaDLQEm = relogio.agora();
    trabalho.motivoDaFalha = "atingiu o limite de " + std::to_string(config.limiteDeFalhas) +
                             " falhas; última: " + nomeDoMotivo(motivo) + " na " + trabalho.impressora;
    const std::string mensagem = trabalho.motivoDaFalha + " | páginas preservadas: " +
                                 std::to_string(trabalho.paginasImpressas()) + "/" +
                                 std::to_string(trabalho.totalPaginas);
    sairDoSpool(std::move(trabalho), dlq, TipoEvento::TRABALHO_NA_DLQ, mensagem);
}

void Spooler::sairDoSpool(TrabalhoImpressao trabalho, std::vector<TrabalhoImpressao>& destino,
                          TipoEvento evento, const std::string& mensagem) {
    const std::string nome = nomeDoTrabalho(trabalho.id);
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        destino.push_back(std::move(trabalho));
        ocupacao--;
    }
    monitor.registrar(evento, nome, mensagem);
    vagas.release();
}

bool Spooler::reenviarDaDLQ(int idTrabalho, std::string& erro) {
    if (!vagas.try_acquire()) {
        erro = "spool cheio; tente de novo quando abrir vaga";
        return false;
    }

    std::unique_lock<std::mutex> trava(mutexFila);
    const auto item = std::find_if(dlq.begin(), dlq.end(),
                                   [&](const TrabalhoImpressao& t) { return t.id == idTrabalho; });
    if (encerrando || item == dlq.end()) {
        erro = encerrando ? SISTEMA_ENCERRANDO
                          : "o trabalho " + nomeDoTrabalho(idTrabalho) + " não está na DLQ";
        trava.unlock();
        vagas.release();
        return false;
    }

    TrabalhoImpressao trabalho = *item;
    dlq.erase(item);
    trabalho.falhas = 0;
    trabalho.motivoDaFalha.clear();

    const int paginasRestantes = trabalho.paginasRestantes;
    ocupacao++;
    inserirNaFila(std::move(trabalho));
    trava.unlock();

    monitor.registrar(TipoEvento::TRABALHO_REENVIADO, nomeDoTrabalho(idTrabalho),
                      "reenviado manualmente da DLQ para a fila (" + std::to_string(paginasRestantes) +
                          " páginas restantes)");
    trabalhosProntos.release();
    return true;
}

void Spooler::encerrar() {
    {
        std::lock_guard<std::mutex> trava(mutexFila);
        if (encerrando) return;
        encerrando = true;
    }
    trabalhosProntos.release();
}

FotoSpooler Spooler::foto() const {
    std::lock_guard<std::mutex> trava(mutexFila);
    FotoSpooler foto;
    foto.fila.assign(fila.begin(), fila.end());
    foto.concluidos = concluidos;
    foto.dlq = dlq;
    foto.capacidade = config.capacidadeDoSpool;
    foto.ocupacao = ocupacao;
    foto.picoDaFila = picoDaFila;
    foto.picoDeOcupacao = picoDeOcupacao;
    return foto;
}
