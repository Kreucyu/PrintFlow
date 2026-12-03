#pragma once

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <random>
#include <string>
#include <vector>

#include "nucleo/Configuracao.hpp"
#include "nucleo/PrintFlow.hpp"

class InterfaceTerminal {
public:
    explicit InterfaceTerminal(const Configuracao& config);
    void executar();

private:
    using Argumentos = std::vector<std::string>;

    struct Comando {
        std::vector<std::string> nomes;
        std::string parametros;
        std::string descricao;
        size_t minimoDeArgumentos = 0;
        std::function<void(const Argumentos&)> acao;

        std::string uso() const { return nomes.front() + " " + parametros; }
    };

    struct Secao {
        std::string titulo;
        std::vector<Comando> comandos;
    };

    std::vector<Secao> criarSecoes();
    void executarLinha(const std::string& linha);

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

    PrintFlow sistema;
    std::mt19937 gerador{42};
    bool logAoVivo = false;
    bool sair = false;
    const std::vector<Secao> secoes;
};
