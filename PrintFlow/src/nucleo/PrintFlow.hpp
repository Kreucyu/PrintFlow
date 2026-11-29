#pragma once
// =============================================================================
// PrintFlow — o "PrintFlow Core": monta e liga todos os componentes.
//
//   Processos ──> Spooler (fila única) ──> Escalonador ──> Impressoras (em Workers)
//                                                  VerificadorDeSaude (heartbeat)
//   Todos ──eventos──> Monitoramento ──> Painel / Prometheus
//
// É a única classe que a interface (terminal) e os testes usam. Assim a
// interface não precisa conhecer os detalhes internos (separação entre
// interface e lógica).
//
// Responsabilidades próprias:
//   - criar os componentes na ordem certa (cada um recebe referências dos
//     que ele usa);
//   - INICIAR as threads (escalonador, verificador de saúde, exportação);
//   - ENCERRAR tudo na ordem certa, sem deixar thread presa (ver encerrar()).
// =============================================================================
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "modelos/Processo.hpp"
#include "monitoramento/Metricas.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Escalonador.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"
#include "nucleo/Relogio.hpp"
#include "nucleo/Spooler.hpp"
#include "nucleo/VerificadorDeSaude.hpp"

class PrintFlow {
public:
    explicit PrintFlow(const Configuracao& configuracao);
    ~PrintFlow();

    PrintFlow(const PrintFlow&) = delete;
    PrintFlow& operator=(const PrintFlow&) = delete;

    void iniciar();
    void encerrar();

    // ----- Processos (clientes) ------------------------------------------------
    int criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos);

    // ----- Workers ----------------------------------------------------------------
    int adicionarWorker(const std::string& nome);
    bool removerWorker(int idWorker);
    bool simularFalhaDoWorker(int idWorker);
    bool recuperarWorker(int idWorker);

    // ----- Impressoras --------------------------------------------------------------
    // idWorker = 0 => usa o primeiro worker (e cria "worker-1" se não houver nenhum).
    int adicionarImpressora(const std::string& nome, double velocidade, int idWorker = 0);
    bool removerImpressora(int idImpressora, bool graciosa = false);
    bool falharImpressora(int idImpressora);
    bool repararImpressora(int idImpressora);

    // ----- DLQ ------------------------------------------------------------------------
    bool reenviarDaDLQ(int idTrabalho, std::string& erro);

    // ----- Observabilidade ---------------------------------------------------------------
    FotoSistema foto(size_t quantidadeDeEventos = 12) const;
    Metricas metricas() const;
    std::string textoPrometheus() const;
    bool exportarPrometheus(const std::string& caminho) const;

    // ----- Acesso para testes e interface ------------------------------------------------
    Spooler& spooler() { return spoolerCentral; }
    Monitoramento& monitoramento() { return monitor; }
    const Relogio& relogio() const { return relogioSimulado; }
    const Configuracao& configuracao() const { return config; }

private:
    void executarExportacao();  // thread opcional de exportação para Prometheus

    // ATENÇÃO: a ordem de declaração é a ordem de CONSTRUÇÃO. Cada componente
    // só pode usar os que foram declarados antes dele.
    const Configuracao config;
    Relogio relogioSimulado;
    Monitoramento monitor;
    Spooler spoolerCentral;
    GerenciadorImpressoras gerenciador;
    Escalonador escalonador;
    VerificadorDeSaude verificador;

    mutable std::mutex mutexProcessos;  // protege a lista de processos
    std::vector<std::unique_ptr<Processo>> processos;
    int proximoIdProcesso = 1;
    bool aceitandoProcessos = true;

    std::mutex mutexCicloDeVida;  // protege iniciado/encerrado
    bool iniciado = false;
    bool encerrado = false;

    std::thread threadExportacao;
    std::mutex mutexExportacao;
    std::condition_variable cvExportacao;
    bool pararExportacao = false;
};
