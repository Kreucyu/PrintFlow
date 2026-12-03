#pragma once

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

    PROCESSO_CRIADO, PROCESSO_ENCERRADO,

    TRABALHO_RECEBIDO,
    FILA_CHEIA,
    TRABALHO_REJEITADO,
    TRABALHO_INICIADO,
    TRABALHO_CONCLUIDO,
    TRABALHO_INTERROMPIDO,
    TRABALHO_DEVOLVIDO,
    TRABALHO_NA_DLQ,
    TRABALHO_REENVIADO,

    IMPRESSORA_ADICIONADA, IMPRESSORA_REMOVIDA, IMPRESSORA_COM_FALHA, IMPRESSORA_REPARADA,

    WORKER_ADICIONADO, WORKER_REMOVIDO,
    WORKER_FALHA_SIMULADA, WORKER_VOLTOU_A_RESPONDER,
    WORKER_DEGRADADO, WORKER_OFFLINE, WORKER_RECUPERANDO,
    WORKER_RECUPERADO,
    WORKER_NORMALIZADO
};

const char* nomeDoTipo(TipoEvento tipo);

enum class CategoriaEvento { TRABALHO, IMPRESSORA, WORKER, FALHA, RECUPERACAO, PROCESSO, SISTEMA };

CategoriaEvento categoriaDoEvento(TipoEvento tipo);
const char* nomeDaCategoria(CategoriaEvento categoria);

struct Evento {
    long long sequencia = 0;
    std::string dataHora;
    double tempoSimulado = 0.0;
    TipoEvento tipo = TipoEvento::SISTEMA;
    std::string origem;
    std::string mensagem;
};

class Monitoramento {
public:
    Monitoramento(const Relogio& relogio, int maximoDeEventos, bool ativo);

    void registrar(TipoEvento tipo, const std::string& origem, const std::string& mensagem);

    void contarPaginaImpressa() {
        if (ativo) paginasImpressas++;
    }

    std::map<TipoEvento, long long> todasAsContagens() const;
    long long totalDePaginasImpressas() const { return paginasImpressas; }
    std::vector<Evento> eventosRecentes(size_t quantidade) const;
    std::vector<Evento> eventosDesde(long long sequencia) const;

    void definirAtivo(bool novoValor) { ativo = novoValor; }
    bool estaAtivo() const { return ativo; }
    bool abrirArquivoDeLog(const std::string& caminho);
    void definirOuvinte(std::function<void(const Evento&)> ouvinte);

private:
    const Relogio& relogio;
    const size_t maximoDeEventos;

    mutable std::mutex mutex;
    std::deque<Evento> eventos;
    std::map<TipoEvento, long long> contagens;
    long long proximaSequencia = 1;
    std::ofstream arquivoDeLog;
    std::function<void(const Evento&)> ouvinte;

    std::atomic<bool> ativo;
    std::atomic<long long> paginasImpressas{0};
};
