// =====================================================================================================
// ARQUIVO: Executor.cpp
//
// O QUE É: a implementação do Executor (ver Executor.hpp). Tudo aqui roda na thread "PrintFlow-Executor".
//
// CONCEITOS DE SO: [SO: TROCA DE MENSAGENS], [SO: ESCALONAMENTO] (FIFO, um comando por vez),
// [SO: TOLERÂNCIA A FALHAS] (um erro num comando vira uma resposta de falha, não derruba o programa).
// =====================================================================================================
#include "gui/Executor.hpp"

#include <exception>

#include "interface/Demonstracao.hpp"

// Executa "acao" e envia a resposta. try/catch funciona como em Java/C#.
// [C++] "const std::exception& erro" ≈ "catch (Exception erro)"; erro.what() ≈ erro.getMessage()/Message.
void Executor::responder(int idComando, const QString& descricao, const std::function<ResultadoComando()>& acao) {
    ResultadoComando resultado;
    try {
        resultado = acao();
    } catch (const std::exception& erro) {
        resultado = ResultadoComando::falha(erro.what());
    }
    // [SO: TROCA DE MENSAGENS] a resposta volta para a thread da janela como mensagem.
    emit comandoConcluido(idComando, descricao, resultado.ok, resultado.mensagem);
}

// Um comando comum vindo da janela (ex.: "adicionar impressora").
// [C++] "[&] { ... }" é uma LAMBDA (≈ "() => { ... }"). O "[&]" diz que ela usa as variáveis de fora
//       por referência (aqui: acao e this). É seguro porque a lambda roda e termina dentro desta função.
void Executor::executar(int idComando, const QString& descricao, const AcaoDeComando& acao) {
    responder(idComando, descricao, [&] {
        if (!simulacaoRodando()) return ResultadoComando::falha("não há simulação rodando; crie uma nova");
        return acao(simulacao->sistema);   // o comando recebe o PrintFlow e faz o que precisa
    });
}

// Cria uma simulação nova e troca a atual por ela.
void Executor::novaSimulacao(int idComando, const QString& descricao, const Configuracao& config, bool montarDemo) {
    responder(idComando, descricao, [&] {
        auto nova = std::make_shared<Simulacao>(proximoIdSimulacao, config);
        // [SO: THREAD] iniciar() cria as threads do núcleo novo (escalonador, verificador de saúde...).
        nova->sistema.iniciar();
        proximoIdSimulacao++;

        // Encerra a anterior com segurança (join das threads dela) ANTES de pôr a nova no lugar.
        encerrarAtual();
        nova->sistema.adicionarWorker("worker-1");
        if (montarDemo) montarDemonstracao(nova->sistema);
        simulacao = nova;
        // Avisa o Coletor (outra thread) para observar a nova, e a Ponte para guardar na lista.
        emit simulacaoTrocada(nova);
        emit simulacaoCriada(nova);
        // [C++] QString("... %1 ... %2").arg(a).arg(b) ≈ String.format / string interpolada do C#.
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

// Chamado quando o programa está fechando.
void Executor::finalizar() {
    encerrarAtual();
    simulacao.reset();   // solta a simulação (o PrintFlow é destruído quando o último dono soltar)
    emit finalizado();   // a Ponte liga este sinal ao Coletor::parar (ver PonteNucleo::iniciar)
}

void Executor::encerrarAtual() {
    if (!simulacaoRodando()) return;
    // [SO: JOIN] encerrar() segue a ordem segura do PrintFlow e espera todas as threads do núcleo
    // terminarem. Pode demorar um pouco, e é por isso que isto roda nesta thread e não na da janela.
    simulacao->sistema.encerrar();
    simulacao->encerrada = true;   // [SO: ATÔMICO] o Coletor lê esta flag em outra thread
}
