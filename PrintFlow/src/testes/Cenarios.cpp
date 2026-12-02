#include "testes/Cenarios.hpp"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <future>
#include <ostream>

#include "interface/Painel.hpp"
#include "nucleo/Formatacao.hpp"
#include "testes/Ferramentas.hpp"

using painel::cor;
namespace cores = painel::cores;

namespace cenarios {
namespace {
constexpr std::chrono::seconds PRAZO_DO_CENARIO{60};

void executarComPrazo(const Cenario& cenario, Verificacao& verificacao) {
    std::future<void> execucao = std::async(std::launch::async, cenario.executar, std::ref(verificacao));
    if (execucao.wait_for(PRAZO_DO_CENARIO) == std::future_status::timeout) {
        painel::imprimirLinha(cor(cores::VERMELHO, "\n RESULTADO: FALHOU") + "  (o cenário travou)");
        std::_Exit(1);
    }
    try {
        execucao.get();
    } catch (const std::exception& erro) {
        verificacao.verificar(false, std::string("exceção inesperada: ") + erro.what());
    }
}
}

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
    const auto inicio = std::chrono::steady_clock::now();
    executarComPrazo(cenario, verificacao);
    const std::chrono::duration<double> duracao = std::chrono::steady_clock::now() - inicio;

    const bool passou = verificacao.passou();
    const std::string resultado = passou ? cor(cores::VERDE, "RESULTADO: PASSOU") : cor(cores::VERMELHO, "RESULTADO: FALHOU");
    painel::imprimirLinha("\n " + resultado + cor(cores::CINZA, "  (" + verificacao.placar() + " verificações · " +
                                                                    decimal(duracao.count()) + " s reais)"));
    return passou;
}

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
