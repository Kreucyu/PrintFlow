#include "gui/Executor.hpp"

#include <exception>

#include "interface/Demonstracao.hpp"

void Executor::executar(int idComando, const QString& descricao, const AcaoDeComando& acao) {
    emit comandoIniciado(idComando, descricao);
    ResultadoComando resultado;
    if (!simulacao) {
        resultado = ResultadoComando::falha("nenhuma simulação ativa");
    } else if (simulacao->encerrada.load()) {
        resultado = ResultadoComando::falha("esta simulação foi encerrada; crie uma nova");
    } else {
        try {
            // A ação chama a API PÚBLICA do PrintFlow, que já é thread-safe
            // (cada método trava os seus próprios mutexes).
            resultado = acao(simulacao->sistema);
        } catch (const std::exception& erro) {
            resultado = ResultadoComando::falha(QString("erro inesperado: ") + erro.what());
        }
    }
    emit comandoConcluido(idComando, descricao, resultado.ok, resultado.mensagem);
}

void Executor::novaSimulacao(int idComando, const Configuracao& config, bool montarDemo) {
    const QString descricao = montarDemo ? "Nova simulação (com demonstração)" : "Nova simulação";
    emit comandoIniciado(idComando, descricao);

    encerrarAtual();  // regra 2: encerra ANTES de soltar a referência

    auto nova = std::make_shared<Simulacao>(proximoIdSimulacao++, config);
    nova->sistema.iniciar();
    nova->sistema.adicionarWorker("worker-1");  // mesmo ponto de partida da CLI
    if (montarDemo) montarDemonstracao(nova->sistema);

    simulacao = nova;  // a anterior (já encerrada) é solta aqui pelo Executor
    emit simulacaoTrocada(nova);
    emit simulacaoCriada(SimulacaoFraca(nova));
    emit comandoConcluido(idComando, descricao, true,
                          QString("simulação #%1 iniciada (1 s simulado = %2 ms)")
                              .arg(nova->id)
                              .arg(config.msReaisPorSegundoSimulado));
}

void Executor::encerrarSimulacao(int idComando) {
    const QString descricao = "Encerrar simulação";
    emit comandoIniciado(idComando, descricao);
    if (!simulacao || simulacao->encerrada.load()) {
        emit comandoConcluido(idComando, descricao, false, "não há simulação rodando");
        return;
    }
    encerrarAtual();
    // Mantemos a referência: a GUI continua mostrando o estado final.
    emit comandoConcluido(idComando, descricao, true,
                          QString("simulação #%1 encerrada com segurança").arg(simulacao->id));
}

void Executor::finalizar() {
    encerrarAtual();
    simulacao.reset();  // o Coletor solta a dele em seguida (Coletor::parar)
    emit finalizado();
}

void Executor::encerrarAtual() {
    if (simulacao && !simulacao->encerrada.load()) {
        simulacao->sistema.encerrar();  // ordem segura de encerramento do núcleo
        simulacao->encerrada.store(true);
    }
}
