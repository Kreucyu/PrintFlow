#pragma once

#include <atomic>
#include <deque>
#include <mutex>
#include <optional>
#include <semaphore>
#include <string>
#include <vector>

#include "modelos/TrabalhoImpressao.hpp"
#include "monitoramento/Monitoramento.hpp"
#include "nucleo/Configuracao.hpp"
#include "nucleo/Relogio.hpp"

struct FotoSpooler {
    std::vector<TrabalhoImpressao> fila;
    std::vector<TrabalhoImpressao> concluidos;
    std::vector<TrabalhoImpressao> dlq;
    int capacidade = 0;
    int ocupacao = 0;
    int picoDaFila = 0;
    int picoDeOcupacao = 0;
};

class Spooler {
public:
    Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor);

    std::optional<int> enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                      const std::string& nomeArquivo, int paginas);

    bool aguardarTrabalhoPronto();
    TrabalhoImpressao retirarProximoTrabalho(PoliticaEscalonamento politica, const std::string& nomeImpressora);

    void concluirTrabalho(TrabalhoImpressao trabalho);
    void devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo);
    bool reenviarDaDLQ(int idTrabalho, std::string& erro);

    void encerrar();
    FotoSpooler foto() const;

private:
    bool esperarVaga();
    void inserirNaFila(TrabalhoImpressao trabalho);
    void enviarParaDLQ(TrabalhoImpressao trabalho, MotivoInterrupcao motivo);
    void sairDoSpool(TrabalhoImpressao trabalho, std::vector<TrabalhoImpressao>& destino,
                     TipoEvento evento, const std::string& mensagem);

    const Configuracao& config;
    const Relogio& relogio;
    Monitoramento& monitor;

    std::counting_semaphore<> vagas;
    std::counting_semaphore<> trabalhosProntos;

    mutable std::mutex mutexFila;
    std::deque<TrabalhoImpressao> fila;
    std::vector<TrabalhoImpressao> concluidos;
    std::vector<TrabalhoImpressao> dlq;
    int proximoId = 1;
    int ocupacao = 0;
    int picoDaFila = 0;
    int picoDeOcupacao = 0;
    std::atomic<bool> encerrando{false};
};
