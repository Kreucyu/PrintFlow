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
#include <atomic>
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
    // Lança std::invalid_argument se a configuração for inválida (Validacao.hpp).
    explicit PrintFlow(const Configuracao& configuracao);
    ~PrintFlow();

    PrintFlow(const PrintFlow&) = delete;
    PrintFlow& operator=(const PrintFlow&) = delete;

    // Confere, sem criar nada, se um PrintFlow com esta configuração poderia
    // começar: valores válidos e arquivo de log acessível. A GUI usa isto ANTES
    // de encerrar a simulação atual.
    static bool podeIniciar(const Configuracao& configuracao, std::string& erro);

    // Devolve false, sem criar nenhuma thread, se o log ou o arquivo do
    // Prometheus pedidos na configuração não puderem ser gravados ('erro' diz
    // por quê) ou se o sistema já foi encerrado.
    bool iniciar(std::string* erro = nullptr);

    // Pode ser chamado várias vezes e por várias threads ao mesmo tempo: TODAS
    // as chamadas só retornam depois que o encerramento terminou. Não pode ser
    // chamado por uma thread do próprio sistema nem pelo ouvinte de eventos
    // (a thread esperaria por ela mesma).
    void encerrar();

    // ----- Processos (clientes) ------------------------------------------------
    // Devolve o id do processo, ou 0 se ele foi recusado ('erro' diz por quê).
    int criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos,
                      std::string* erro = nullptr);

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
    // Grava num arquivo temporário e só então substitui o destino. Se algo
    // falhar, o arquivo anterior fica como estava, o temporário é apagado e
    // 'erro' explica o motivo (erros de arquivo não lançam exceção).
    bool exportarPrometheus(const std::string& caminho, std::string* erro = nullptr) const;
    // Quantas exportações automáticas (periódicas e a final) falharam.
    long long falhasDeExportacao() const { return totalDeFalhasDeExportacao.load(); }

    // ----- Acesso para testes e interface ------------------------------------------------
    Spooler& spooler() { return spoolerCentral; }
    Monitoramento& monitoramento() { return monitor; }
    const Relogio& relogio() const { return relogioSimulado; }
    const Configuracao& configuracao() const { return config; }

private:
    // Ciclo de vida. INTERROMPIDO = o encerramento lançou uma exceção no meio;
    // a próxima chamada a encerrar() tenta de novo.
    enum class Fase { NOVO, INICIADO, ENCERRANDO, INTERROMPIDO, ENCERRADO };
    void encerrarTudo();            // os passos do encerramento, na ordem certa
    void mudarFase(Fase novaFase);  // muda a fase e acorda quem espera em encerrar()

    void executarExportacao();   // thread opcional de exportação para Prometheus
    void exportarEAvisar();      // uma exportação automática; avisa se falhar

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

    std::mutex mutexCicloDeVida;            // protege 'fase'
    std::condition_variable cvCicloDeVida;  // avisa quando o encerramento termina
    Fase fase = Fase::NOVO;

    std::thread threadExportacao;
    std::mutex mutexExportacao;
    std::condition_variable cvExportacao;
    bool pararExportacao = false;

    mutable std::mutex mutexArquivoExportado;  // uma gravação por vez neste sistema
    // Só muda na thread de exportação e, depois do join dela, em encerrarTudo().
    long long falhasSeguidasDeExportacao = 0;
    std::atomic<long long> totalDeFalhasDeExportacao{0};
};
