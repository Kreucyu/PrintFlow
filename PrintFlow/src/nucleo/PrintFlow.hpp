// =====================================================================================================
// ARQUIVO: PrintFlow.hpp
//
// O QUE É:
//   A "fachada" (facade) do sistema: o objeto que MONTA e LIGA todas as peças (relógio, monitoramento,
//   spooler, gerenciador de impressoras, escalonador, verificador de saúde, processos) e oferece uma API
//   simples para a CLI e para a GUI ("adicionar impressora", "criar processo", "foto", "encerrar"...).
//   CLI e GUI só conversam com o núcleo por esta classe.
//
// CONCEITOS DE SO:
//   [SO: THREAD]  cria as threads do escalonador, do verificador e (opcional) da exportação de métricas.
//   [SO: JOIN]    encerrar() termina tudo numa ORDEM segura e espera (join) todas as threads.
//   [SO: MUTEX]   travas próprias: processos, ciclo de vida, exportação e arquivo.
//   [SO: DEADLOCK] ordem global das travas (doc 05):
//                 mutexCicloDeVida -> mutexArquivo -> mutexProcessos -> mutexRegistro
//                 -> (mutex de uma Impressora | mutexFila) -> Monitoramento -> saída do terminal
// =====================================================================================================
#pragma once

#include <condition_variable>
#include <cstddef>
#include <memory>    // std::unique_ptr (ponteiro com DONO ÚNICO)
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
    // Lança exceção (std::invalid_argument) se a configuração for inválida. ≈ "throw new IllegalArgumentException".
    explicit PrintFlow(const Configuracao& configuracao);
    ~PrintFlow();   // chama encerrar(): nenhuma thread fica viva depois que o PrintFlow some

    PrintFlow(const PrintFlow&) = delete;
    PrintFlow& operator=(const PrintFlow&) = delete;

    void iniciar();    // abre o log, inicia as threads do escalonador e do verificador
    void encerrar();   // encerra tudo em ordem e faz join de todas as threads

    // Cria um processo (uma thread produtora) com a lista de pedidos. Devolve o id (0 = recusado).
    int criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos);

    // Os métodos abaixo só repassam o pedido para quem cuida dele (o gerenciador ou o spooler).
    // [C++] Métodos com o corpo escrito aqui no .hpp, como em Java/C#.
    int adicionarWorker(const std::string& nome) { return gerenciador.adicionarWorker(nome); }
    bool removerWorker(int idWorker) { return gerenciador.removerWorker(idWorker); }
    bool simularFalhaDoWorker(int idWorker) { return gerenciador.simularFalhaDoWorker(idWorker); }
    bool recuperarWorker(int idWorker) { return gerenciador.recuperarWorker(idWorker); }

    // [C++] "int idWorker = 0" = parâmetro com valor padrão (pode ser omitido na chamada), como no C#.
    int adicionarImpressora(const std::string& nome, double velocidade, int idWorker = 0) {
        return gerenciador.adicionarImpressora(nome, velocidade, idWorker);
    }
    bool removerImpressora(int idImpressora, bool graciosa = false) {
        return gerenciador.removerImpressora(idImpressora, graciosa);
    }
    bool falharImpressora(int idImpressora) { return gerenciador.falharImpressora(idImpressora); }
    bool repararImpressora(int idImpressora) { return gerenciador.repararImpressora(idImpressora); }

    bool reenviarDaDLQ(int idTrabalho, std::string& erro) {
        return spooler.reenviarDaDLQ(idTrabalho, erro);
    }

    // Fotografia do sistema inteiro (cópias) para as telas e as métricas.
    FotoSistema foto(size_t quantidadeDeEventos = 12) const;
    std::string textoPrometheus() const;                          // métricas no formato do Prometheus
    bool exportarPrometheus(const std::string& caminho) const;    // grava esse texto num arquivo

    Monitoramento& monitoramento() { return monitor; }
    const Relogio& relogio() const { return relogioSimulado; }
    const Configuracao& configuracao() const { return config; }

private:
    void encerrarProcessos();
    void encerrarExportacao();
    void executarExportacao();   // corpo da thread (opcional) de exportação periódica

    // As peças do sistema. [C++] IMPORTANTE: os campos são construídos NA ORDEM EM QUE APARECEM AQUI
    // (e destruídos na ordem inversa). Por isso o relógio e o monitoramento vêm antes do spooler, que vem
    // antes do gerenciador, e assim por diante: cada peça só usa peças que já existem.
    // Repare que são objetos "de verdade" (não ponteiros): moram DENTRO do PrintFlow.
    const Configuracao config;          // cópia da configuração (fixa)
    Relogio relogioSimulado;
    Monitoramento monitor;
    Spooler spooler;
    GerenciadorImpressoras gerenciador;
    Escalonador escalonador;
    VerificadorDeSaude verificador;

    // [SO: MUTEX] Lista de processos.
    // [C++] std::unique_ptr<Processo> = ponteiro com DONO ÚNICO: o Processo é destruído quando o vector
    //       for destruído. Usamos ponteiro porque um Processo não pode ser copiado nem movido de lugar.
    mutable std::mutex mutexProcessos;
    std::vector<std::unique_ptr<Processo>> processos;
    bool aceitandoProcessos = true;

    // [SO: MUTEX] Ciclo de vida: impede iniciar/encerrar ao mesmo tempo ou duas vezes.
    std::mutex mutexCicloDeVida;
    bool iniciado = false;
    bool encerrado = false;

    // Thread opcional que exporta as métricas periodicamente ([SO: MONITOR] mutex + cv + flag "parar").
    std::thread threadExportacao;
    std::mutex mutexExportacao;
    std::condition_variable cvExportacao;
    bool pararExportacao = false;
    mutable std::mutex mutexArquivo;   // só uma gravação do arquivo por vez
};
