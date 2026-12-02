// =====================================================================================================
// ARQUIVO: Monitoramento.hpp
//
// O QUE É:
//   O "observador" do sistema: guarda o histórico de EVENTOS (o que aconteceu, quando e onde), conta
//   quantos eventos de cada tipo houve e conta as páginas impressas. Também pode escrever um arquivo de log.
//   Ele só OBSERVA: desligar o monitoramento não muda o funcionamento do sistema (só param os contadores).
//
// CONCEITOS DE SO:
//   [SO: MUTEX]   várias threads registram eventos ao mesmo tempo -> o histórico é protegido por um mutex.
//   [SO: ATÔMICO] "paginasImpressas" e "ativo" são atômicos (só somar 1 / ligar e desligar; mutex seria exagero).
//   [SO: DEADLOCK] o Monitoramento é a "folha" da ordem das travas: ele NÃO chama nenhuma outra parte do
//                  sistema, então qualquer um pode chamá-lo com segurança (de preferência sem segurar travas).
// =====================================================================================================
#pragma once

#include <atomic>
#include <deque>
#include <fstream>      // std::ofstream (arquivo de log)
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "nucleo/Relogio.hpp"

// Todos os tipos de evento do sistema.
enum class TipoEvento {
    SISTEMA,                                  // iniciado, encerrando, encerrado, erros de exportação

    PROCESSO_CRIADO, PROCESSO_ENCERRADO,

    TRABALHO_RECEBIDO,                        // entrou na fila do spool
    FILA_CHEIA,                               // spool cheio: o processo vai esperar vaga (backpressure)
    TRABALHO_REJEITADO,                       // não conseguiu vaga a tempo (ou encerramento)
    TRABALHO_INICIADO,                        // o escalonador entregou a uma impressora
    TRABALHO_CONCLUIDO,
    TRABALHO_INTERROMPIDO,                    // parou no meio (remoção, falha, worker caiu...)
    TRABALHO_DEVOLVIDO,                       // voltou para a fila depois de interrompido
    TRABALHO_NA_DLQ,                          // falhou vezes demais
    TRABALHO_REENVIADO,                       // saiu da DLQ e voltou para a fila

    IMPRESSORA_ADICIONADA, IMPRESSORA_REMOVIDA, IMPRESSORA_COM_FALHA, IMPRESSORA_REPARADA,

    WORKER_ADICIONADO, WORKER_REMOVIDO,
    WORKER_FALHA_SIMULADA, WORKER_VOLTOU_A_RESPONDER,
    WORKER_DEGRADADO, WORKER_OFFLINE, WORKER_RECUPERANDO,
    WORKER_RECUPERADO,                        // RECOVERING -> ONLINE
    WORKER_NORMALIZADO                        // DEGRADED -> ONLINE (só tinha atrasado)
};

// [C++] Só a DECLARAÇÃO da função (o corpo está no .cpp). Equivale a uma assinatura numa interface.
const char* nomeDoTipo(TipoEvento tipo);

// Categorias usadas nos filtros da tela de eventos (CLI e GUI).
enum class CategoriaEvento { TRABALHO, IMPRESSORA, WORKER, FALHA, RECUPERACAO, PROCESSO, SISTEMA };

CategoriaEvento categoriaDoEvento(TipoEvento tipo);
const char* nomeDaCategoria(CategoriaEvento categoria);

// Um evento registrado.
struct Evento {
    long long sequencia = 0;        // número crescente (1, 2, 3...): permite pedir "só os eventos novos"
    std::string dataHora;           // horário real (do computador)
    double tempoSimulado = 0.0;     // horário no relógio simulado
    TipoEvento tipo = TipoEvento::SISTEMA;
    std::string origem;             // quem gerou (ex.: "Impressora A", "J3", "worker-2")
    std::string mensagem;
};

class Monitoramento {
public:
    Monitoramento(const Relogio& relogio, int maximoDeEventos, bool ativo);

    // Registra um evento. Chamado por MUITAS threads (processos, impressoras, escalonador...).
    void registrar(TipoEvento tipo, const std::string& origem, const std::string& mensagem);

    // [SO: ATÔMICO] Soma 1 sem trava: "paginasImpressas++" num atômico é uma operação indivisível
    // (≈ AtomicLong.incrementAndGet() / Interlocked.Increment). Chamado a cada página confirmada.
    void contarPaginaImpressa() {
        if (ativo) paginasImpressas++;
    }

    std::map<TipoEvento, long long> todasAsContagens() const;          // cópia das contagens
    long long totalDePaginasImpressas() const { return paginasImpressas; }
    std::vector<Evento> eventosRecentes(size_t quantidade) const;       // os N últimos
    std::vector<Evento> eventosDesde(long long sequencia) const;        // os que vieram depois de "sequencia"

    void definirAtivo(bool novoValor) { ativo = novoValor; }
    bool estaAtivo() const { return ativo; }
    bool abrirArquivoDeLog(const std::string& caminho);
    // "Ouvinte": função chamada a cada evento novo (a CLI usa para imprimir os eventos ao vivo).
    // [C++] std::function<void(const Evento&)> ≈ Consumer<Evento> (Java) / Action<Evento> (C#).
    void definirOuvinte(std::function<void(const Evento&)> ouvinte);

private:
    const Relogio& relogio;
    const size_t maximoDeEventos;

    // [SO: MUTEX] Protege tudo abaixo (histórico, contagens, arquivo e ouvinte).
    mutable std::mutex mutex;
    std::deque<Evento> eventos;                      // histórico limitado (os mais antigos saem pela frente)
    std::map<TipoEvento, long long> contagens;       // quantos eventos de cada tipo
    long long proximaSequencia = 1;
    std::ofstream arquivoDeLog;
    std::function<void(const Evento&)> ouvinte;

    // [SO: ATÔMICO] Lidos e escritos por várias threads sem trava.
    std::atomic<bool> ativo;
    std::atomic<long long> paginasImpressas{0};
};
