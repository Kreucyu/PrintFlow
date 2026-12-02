// =====================================================================================================
// ARQUIVO: InterfaceTerminal.hpp
//
// O QUE É:
//   O modo interativo da CLI: mostra o prompt "printflow>", lê um comando por linha e chama o método
//   certo do PrintFlow (ex.: "add-impressora A 2" -> sistema.adicionarImpressora("A", 2)).
//
// Esta classe roda na thread PRINCIPAL do programa (a do main). As threads do simulador (processos,
// impressoras, escalonador, verificador) continuam rodando "por baixo" enquanto o usuário digita.
// =====================================================================================================
#pragma once

#include <cstddef>
#include <functional>
#include <iosfwd>      // declarações antecipadas de std::ostream (sem incluir o <iostream> inteiro)
#include <random>      // std::mt19937: gerador de números aleatórios (≈ java.util.Random / System.Random)
#include <string>
#include <vector>

#include "nucleo/Configuracao.hpp"
#include "nucleo/PrintFlow.hpp"

class InterfaceTerminal {
public:
    explicit InterfaceTerminal(const Configuracao& config);
    void executar();   // o laço "lê comando -> executa" até o usuário digitar "sair"

private:
    // [C++] "using X = Y" cria um apelido de tipo (≈ "using X = Y;" do C#). Argumentos = lista de textos.
    using Argumentos = std::vector<std::string>;

    // Um comando da CLI: nomes aceitos, texto de uso, descrição, mínimo de argumentos e a AÇÃO.
    struct Comando {
        std::vector<std::string> nomes;     // ex.: {"sair", "exit", "quit"}
        std::string parametros;             // ex.: "<nome> <pág/s> [idWorker]"
        std::string descricao;
        size_t minimoDeArgumentos = 0;
        // A ação é uma função que recebe os argumentos. ≈ Consumer<List<String>> / Action<List<string>>.
        std::function<void(const Argumentos&)> acao;

        std::string uso() const { return nomes.front() + " " + parametros; }
    };

    // Um grupo de comandos (as seções da "ajuda").
    struct Secao {
        std::string titulo;
        std::vector<Comando> comandos;
    };

    std::vector<Secao> criarSecoes();               // a TABELA de comandos (ver o .cpp)
    void executarLinha(const std::string& linha);   // acha o comando digitado e executa

    void mostrarBoasVindas();
    void mostrarAjuda();
    void mostrarConfiguracao();
    void mostrarPainel(std::ostream& saida);
    void mostrarRelatorio();
    void mostrarRelatorioFinal();
    void monitorarAoVivo(double segundos);
    void ligarLogAoVivo(bool ligar);
    void exportarPrometheus(const Argumentos& argumentos);

    void criarProcesso(const std::string& nome, const std::vector<PedidoDeImpressao>& pedidos);
    void criarCarga(const Argumentos& argumentos);
    void adicionarImpressora(const Argumentos& argumentos);
    void removerImpressora(const Argumentos& argumentos);
    void reenviarTrabalho(const Argumentos& argumentos);
    void montarDemonstracao();

    PrintFlow sistema;               // o simulador inteiro (criado junto com a interface)
    std::mt19937 gerador{42};        // semente FIXA (42): o comando "carga" gera sempre a mesma sequência
    bool logAoVivo = false;
    bool sair = false;
    const std::vector<Secao> secoes;
};
