// =====================================================================================================
// ARQUIVO: Cenarios.cpp
//
// O QUE É: roda os cenários de teste, mostra o resultado de cada um e o resumo final.
//
// CONCEITOS DE SO:
//   [SO: THREAD] cada cenário roda numa thread separada (std::async), vigiada pela thread principal.
//   [SO: DEADLOCK] o "cão de guarda" (watchdog): se um cenário não termina em 60 s, consideramos que
//   travou (deadlock ou espera infinita) e o programa sai com erro, em vez de ficar parado para sempre.
//   Detectar travamento por TEMPO LIMITE é uma técnica real usada em sistemas operacionais e servidores.
// =====================================================================================================
#include "testes/Cenarios.hpp"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <future>     // std::async e std::future (≈ CompletableFuture do Java / Task do C#)
#include <ostream>

#include "interface/Painel.hpp"
#include "nucleo/Formatacao.hpp"
#include "testes/Ferramentas.hpp"

// [C++] "using painel::cor;" permite escrever só "cor(...)" (≈ import static do Java).
//       "namespace cores = painel::cores;" cria um apelido curto para o namespace.
using painel::cor;
namespace cores = painel::cores;

namespace cenarios {
namespace {
constexpr std::chrono::seconds PRAZO_DO_CENARIO{60};

// Roda o cenário com prazo máximo.
void executarComPrazo(const Cenario& cenario, Verificacao& verificacao) {
    // [SO: THREAD] std::async(std::launch::async, ...) cria uma thread nova que roda o cenário e devolve
    // um "future" (≈ Task do C# / Future do Java) para acompanhar o resultado.
    // std::ref(verificacao) = passa a verificação por REFERÊNCIA (senão o C++ copiaria o objeto).
    std::future<void> execucao = std::async(std::launch::async, cenario.executar, std::ref(verificacao));
    // [SO: DEADLOCK] espera no máximo 60 s. Se estourar, o cenário travou.
    if (execucao.wait_for(PRAZO_DO_CENARIO) == std::future_status::timeout) {
        painel::imprimirLinha(cor(cores::VERMELHO, "\n RESULTADO: FALHOU") + "  (o cenário travou)");
        // Uma thread travada não pode ser "matada" com segurança nem esperada (join nunca voltaria).
        // Então encerramos o PROCESSO inteiro na hora, com código de erro 1 (o CTest vê a falha).
        std::_Exit(1);
    }
    try {
        execucao.get();   // se o cenário lançou exceção, ela "reaparece" aqui (≈ task.Result / future.get())
    } catch (const std::exception& erro) {
        verificacao.verificar(false, std::string("exceção inesperada: ") + erro.what());
    }
}
}

// [C++] "static" numa variável local = criada UMA vez só, na primeira chamada (≈ inicialização preguiçosa
//       de um singleton). "[] { ... }()" é uma lambda chamada na mesma hora, só para montar a lista.
//       O C++ garante que essa inicialização é segura mesmo com várias threads chamando ao mesmo tempo.
const std::vector<Cenario>& catalogo() {
    static const std::vector<Cenario> todos = [] {
        std::vector<Cenario> lista = cenariosBasicos();
        for (const Cenario& cenario : cenariosDeRobustez()) lista.push_back(cenario);
        return lista;
    }();
    return todos;
}

void listar(std::ostream& saida) {
    saida << '\n' << cor(cores::NEGRITO, " CENÁRIOS DE TESTE E DEMONSTRAÇÃO") << '\n';
    for (const Cenario& cenario : catalogo()) {
        saida << "  " << painel::ajustar(std::to_string(cenario.numero), 3, true) << "  "
              << painel::ajustar(cenario.titulo, 36) << cor(cores::CINZA, cenario.conceitos) << '\n';
    }
    saida << cor(cores::CINZA, "  use: cenario <n>   ou   testes (todos)") << '\n';
}

// Roda UM cenário: imprime o cabeçalho, executa com prazo, mede o tempo real e mostra PASSOU/FALHOU.
bool executar(int numero) {
    const int quantidade = static_cast<int>(catalogo().size());
    if (numero < 1 || numero > quantidade) {
        painel::imprimirLinha(cor(cores::VERMELHO, " Cenário " + std::to_string(numero) + " não existe (use 1 a " +
                                                       std::to_string(quantidade) + ")."));
        return false;
    }

    const Cenario& cenario = catalogo()[static_cast<size_t>(numero - 1)];
    const std::string linha = cor(cores::AZUL, std::string(96, '='));
    painel::imprimirLinha("\n" + linha);
    painel::imprimirLinha(cor(cores::NEGRITO, " CENÁRIO " + std::to_string(numero) + " · " + cenario.titulo));
    painel::imprimirLinha(cor(cores::CINZA, " Conceitos: " + cenario.conceitos));
    painel::imprimirLinha(linha);

    Verificacao verificacao;
    // steady_clock = relógio que só anda para frente (≈ System.nanoTime() / Stopwatch), bom para medir.
    const auto inicio = std::chrono::steady_clock::now();
    executarComPrazo(cenario, verificacao);
    const std::chrono::duration<double> duracao = std::chrono::steady_clock::now() - inicio;

    const bool passou = verificacao.passou();
    const std::string resultado = passou ? cor(cores::VERDE, "RESULTADO: PASSOU") : cor(cores::VERMELHO, "RESULTADO: FALHOU");
    painel::imprimirLinha("\n " + resultado + cor(cores::CINZA, "  (" + verificacao.placar() + " verificações · " +
                                                                    decimal(duracao.count()) + " s reais)"));
    return passou;
}

// Roda todos os cenários em sequência e imprime um resumo com ✔/✘.
int executarTodos() {
    std::string resumo;
    int falhas = 0;
    for (const Cenario& cenario : catalogo()) {
        const bool passou = executar(cenario.numero);
        if (!passou) falhas++;
        resumo += "\n  " + (passou ? cor(cores::VERDE, "✔") : cor(cores::VERMELHO, "✘")) + " " +
                  painel::ajustar(std::to_string(cenario.numero), 3, true) + "  " + cenario.titulo;
    }

    painel::imprimirLinha("\n" + cor(cores::NEGRITO, " RESUMO DOS CENÁRIOS") + resumo);
    painel::imprimirLinha(falhas == 0 ? cor(cores::VERDE, "\n Todos os cenários passaram.")
                                      : cor(cores::VERMELHO, "\n " + std::to_string(falhas) + " cenário(s) falharam."));
    return falhas;
}
}
