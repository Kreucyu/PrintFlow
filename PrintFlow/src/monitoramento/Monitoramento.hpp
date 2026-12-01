#pragma once
// =============================================================================
// Monitoramento — registra EVENTOS (log) e CONTADORES (métricas).
//
// Responsabilidade: OBSERVAR. O monitoramento nunca decide nada sobre a
// impressão; se ele for desligado, o sistema continua imprimindo igual
// (dá para provar isso com o comando "monitoramento off").
//
// Inspiração:
//   - Prometheus: contadores do tipo "total de X desde o início".
//   - Logs estruturados: cada evento tem horário, tipo, origem e mensagem.
//
// Como as métricas de contagem são calculadas? A partir dos eventos REAIS:
// cada chamada a registrar() incrementa o contador daquele tipo de evento.
// Ex.: "trabalhos concluídos" = quantos eventos TRABALHO_CONCLUIDO ocorreram.
//
// Padrão Observer (forma mínima): a interface pode se cadastrar como
// "ouvinte" e ser avisada de cada evento (log ao vivo no terminal). O
// Monitoramento não sabe nada de cores ou de terminal.
//
// Concorrência: várias threads registram eventos ao mesmo tempo, então tudo
// é protegido por 'mutex'. Esta trava é uma "folha": quem está aqui dentro
// nunca chama outra classe do sistema, por isso ela não participa de
// nenhum ciclo de espera (não causa deadlock).
// =============================================================================
#include <atomic>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "nucleo/Relogio.hpp"

enum class TipoEvento {
    SISTEMA,
    // Processos
    PROCESSO_CRIADO, PROCESSO_ENCERRADO,
    // Trabalhos
    TRABALHO_RECEBIDO,      // entrou na fila do spool
    FILA_CHEIA,             // produtor encontrou o spool lotado (backpressure)
    TRABALHO_REJEITADO,     // não conseguiu vaga a tempo
    TRABALHO_INICIADO,      // escalonador entregou para uma impressora
    TRABALHO_CONCLUIDO,
    TRABALHO_INTERROMPIDO,  // saiu da impressora antes do fim
    TRABALHO_DEVOLVIDO,     // voltou para a fila (será reprocessado)
    TRABALHO_NA_DLQ,        // passou do limite de falhas
    TRABALHO_REENVIADO,     // tirado da DLQ manualmente
    // Impressoras
    IMPRESSORA_ADICIONADA, IMPRESSORA_REMOVIDA, IMPRESSORA_COM_FALHA, IMPRESSORA_REPARADA,
    // Workers
    WORKER_ADICIONADO, WORKER_REMOVIDO,
    WORKER_FALHA_SIMULADA, WORKER_VOLTOU_A_RESPONDER,
    WORKER_DEGRADADO, WORKER_OFFLINE, WORKER_RECUPERANDO,
    WORKER_RECUPERADO,      // RECOVERING -> ONLINE
    WORKER_NORMALIZADO      // DEGRADED  -> ONLINE
};

const char* nomeDoTipo(TipoEvento tipo);

// Categoria de um evento (usada para filtrar na GUI). Cada tipo pertence a
// exatamente uma categoria. Função pura: não guarda estado.
enum class CategoriaEvento { TRABALHO, IMPRESSORA, WORKER, FALHA, RECUPERACAO, PROCESSO, SISTEMA };

CategoriaEvento categoriaDoEvento(TipoEvento tipo);
const char* nomeDaCategoria(CategoriaEvento categoria);

struct Evento {
    long long sequencia = 0;     // número do evento (ordem de registro)
    std::string dataHora;        // horário de parede, ex.: 2026-11-28 14:03:22.123
    double tempoSimulado = 0.0;  // relógio da simulação
    TipoEvento tipo = TipoEvento::SISTEMA;
    std::string origem;          // quem gerou: "J12", "Impressora A", "worker-1", "P3"
    std::string mensagem;
};

class Monitoramento {
public:
    Monitoramento(const Relogio& relogio, int maximoDeEventos, bool ativo);

    // Chamado por TODAS as outras classes quando algo acontece.
    void registrar(TipoEvento tipo, const std::string& origem, const std::string& mensagem);

    // Contador de páginas: incrementado pela thread da impressora a cada
    // página confirmada. Usa std::atomic porque é só "somar 1" e acontece
    // muitas vezes — um mutex aqui seria exagero.
    void contarPaginaImpressa();

    // ----- Consultas (usadas pelo painel e pela exportação) -----------------
    long long contagem(TipoEvento tipo) const;
    std::map<TipoEvento, long long> todasAsContagens() const;
    long long totalDePaginasImpressas() const;
    std::vector<Evento> eventosRecentes(size_t quantidade) const;
    // Eventos com número de sequência MAIOR que 'sequencia' (os novos desde a
    // última consulta). Se o histórico em memória já descartou alguns, o
    // primeiro devolvido terá sequência > sequencia + 1: quem chama percebe a lacuna.
    std::vector<Evento> eventosDesde(long long sequencia) const;

    // ----- Configuração em tempo de execução --------------------------------
    void definirAtivo(bool ativo);
    bool estaAtivo() const;
    bool abrirArquivoDeLog(const std::string& caminho);
    // Quantos eventos não puderam ser gravados no arquivo de log (ex.: disco
    // cheio). Eles continuam no histórico em memória e nos contadores.
    long long falhasDeGravacaoNoLog() const;

    // Observer: a função recebida é chamada a cada novo evento.
    // ATENÇÃO: ela roda com o mutex do Monitoramento travado, então NÃO pode
    // chamar o Monitoramento de volta (isso seria um auto-deadlock).
    void definirOuvinte(std::function<void(const Evento&)> ouvinte);

private:
    const Relogio& relogio;
    const size_t maximoDeEventos;

    mutable std::mutex mutex;                // protege tudo abaixo
    std::deque<Evento> eventos;              // histórico (anel: descarta os mais antigos)
    std::map<TipoEvento, long long> contagens;
    long long proximaSequencia = 1;
    std::ofstream arquivoDeLog;
    long long falhasDoLog = 0;
    std::function<void(const Evento&)> ouvinte;

    std::atomic<bool> ativo;
    std::atomic<long long> paginasImpressas{0};
};
