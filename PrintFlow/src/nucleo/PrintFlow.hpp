#pragma once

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

    int criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos);

    int adicionarWorker(const std::string& nome) { return gerenciador.adicionarWorker(nome); }
    bool removerWorker(int idWorker) { return gerenciador.removerWorker(idWorker); }
    bool simularFalhaDoWorker(int idWorker) { return gerenciador.simularFalhaDoWorker(idWorker); }
    bool recuperarWorker(int idWorker) { return gerenciador.recuperarWorker(idWorker); }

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

    FotoSistema foto(size_t quantidadeDeEventos = 12) const;
    std::string textoPrometheus() const;
    bool exportarPrometheus(const std::string& caminho) const;

    Monitoramento& monitoramento() { return monitor; }
    const Relogio& relogio() const { return relogioSimulado; }
    const Configuracao& configuracao() const { return config; }

private:
    void encerrarProcessos();
    void encerrarExportacao();
    void executarExportacao();

    const Configuracao config;
    Relogio relogioSimulado;
    Monitoramento monitor;
    Spooler spooler;
    GerenciadorImpressoras gerenciador;
    Escalonador escalonador;
    VerificadorDeSaude verificador;

    mutable std::mutex mutexProcessos;
    std::vector<std::unique_ptr<Processo>> processos;
    bool aceitandoProcessos = true;

    std::mutex mutexCicloDeVida;
    bool iniciado = false;
    bool encerrado = false;

    std::thread threadExportacao;
    std::mutex mutexExportacao;
    std::condition_variable cvExportacao;
    bool pararExportacao = false;
    mutable std::mutex mutexArquivo;
};
