#include "gui/Executor.hpp"

#include <exception>

#include "interface/Demonstracao.hpp"

void Executor::responder(int idComando, const QString& descricao, const std::function<ResultadoComando()>& acao) {
    ResultadoComando resultado;
    try {
        resultado = acao();
    } catch (const std::exception& erro) {
        resultado = ResultadoComando::falha(erro.what());
    }
    emit comandoConcluido(idComando, descricao, resultado.ok, resultado.mensagem);
}

void Executor::executar(int idComando, const QString& descricao, const AcaoDeComando& acao) {
    responder(idComando, descricao, [&] {
        if (!simulacaoRodando()) return ResultadoComando::falha("não há simulação rodando; crie uma nova");
        return acao(simulacao->sistema);
    });
}

void Executor::novaSimulacao(int idComando, const QString& descricao, const Configuracao& config, bool montarDemo) {
    responder(idComando, descricao, [&] {
        auto nova = std::make_shared<Simulacao>(proximoIdSimulacao, config);
        nova->sistema.iniciar();
        proximoIdSimulacao++;

        encerrarAtual();
        nova->sistema.adicionarWorker("worker-1");
        if (montarDemo) montarDemonstracao(nova->sistema);
        simulacao = nova;
        emit simulacaoTrocada(nova);
        emit simulacaoCriada(nova);
        return ResultadoComando::sucesso(QString("simulação #%1 iniciada (1 s simulado = %2 ms)")
                                             .arg(nova->id)
                                             .arg(config.msReaisPorSegundoSimulado));
    });
}

void Executor::encerrarSimulacao(int idComando, const QString& descricao) {
    responder(idComando, descricao, [&] {
        if (!simulacaoRodando()) return ResultadoComando::falha("não há simulação rodando");
        encerrarAtual();
        return ResultadoComando::sucesso(QString("simulação #%1 encerrada com segurança").arg(simulacao->id));
    });
}

void Executor::finalizar() {
    encerrarAtual();
    simulacao.reset();
    emit finalizado();
}

void Executor::encerrarAtual() {
    if (!simulacaoRodando()) return;
    simulacao->sistema.encerrar();
    simulacao->encerrada = true;
}
