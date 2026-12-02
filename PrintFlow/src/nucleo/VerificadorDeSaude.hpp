// =====================================================================================================
// ARQUIVO: VerificadorDeSaude.hpp
//
// O QUE É:
//   Uma thread que, de tempos em tempos (intervaloHeartbeat), confere o heartbeat de cada worker e decide
//   se ele está ONLINE, DEGRADED, OFFLINE ou RECOVERING.
//
// CONCEITOS DE SO:
//   [SO: THREAD]              thread própria, periódica.
//   [SO: TIMER]               acorda periodicamente, como um timer de hardware gerando eventos.
//   [SO: MONITOR]             dorme numa variável de condição COM tempo limite: acorda pelo tempo (verifica)
//                             ou pelo aviso "parar" (encerramento), sem esperar o intervalo inteiro.
//   [SO: TOLERÂNCIA A FALHAS] detecção de falha por timeout.
// =====================================================================================================
#pragma once

#include <condition_variable>
#include <map>        // std::map ≈ TreeMap (Java) / SortedDictionary (C#)
#include <mutex>
#include <thread>

#include "nucleo/Configuracao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"

class Relogio;

class VerificadorDeSaude {
public:
    VerificadorDeSaude(const Configuracao& config, const Relogio& relogio, GerenciadorImpressoras& gerenciador);
    ~VerificadorDeSaude();

    void iniciar();    // [SO: THREAD] cria a thread
    void encerrar();   // avisa "parar" e faz join

private:
    void executar();                                       // laço periódico da thread
    void verificarUmaVez();                                // uma rodada de verificação
    EstadoWorker proximoEstado(const SaudeDoWorker& worker);   // a "máquina de estados" do worker

    const Configuracao& config;
    const Relogio& relogio;
    GerenciadorImpressoras& gerenciador;

    // Quantos heartbeats seguidos cada worker em RECOVERING já deu (id do worker -> contagem).
    // Só a thread do verificador usa este mapa, então ele não precisa de trava.
    std::map<int, int> heartbeatsSeguidos;

    // [SO: MONITOR] mutex + cv + flag "parar": o jeito de acordar a thread na hora do encerramento.
    std::mutex mutex;
    std::condition_variable cv;
    bool parar = false;
    std::thread thread;
};
