#pragma once
// =============================================================================
// InterfaceTerminal — o terminal interativo (lê comandos e mostra o painel).
//
// Separação entre interface e lógica: esta classe só conversa com a classe
// PrintFlow (o Core) e com o Painel (desenho). Ela não mexe em fila, semáforo
// ou thread diretamente. Dá para trocar o terminal por uma interface gráfica
// sem mudar uma linha do núcleo.
// =============================================================================
#include <random>
#include <string>
#include <vector>

#include "nucleo/Configuracao.hpp"
#include "nucleo/PrintFlow.hpp"

class InterfaceTerminal {
public:
    explicit InterfaceTerminal(const Configuracao& config);
    // Laço principal: lê comando, executa, repete. Devolve false se o sistema
    // não pôde ser iniciado (o motivo é mostrado em std::cerr).
    bool executar();

private:
    // Devolve false quando o usuário pede para sair.
    bool executarComando(const std::vector<std::string>& partes);

    void mostrarBoasVindas();
    void mostrarAjuda();
    void mostrarConfiguracao();
    void monitorarAoVivo(double segundos);
    void montarDemonstracao();

    void comandoProcesso(const std::vector<std::string>& partes);
    void comandoImprimir(const std::vector<std::string>& partes);
    void comandoCarga(const std::vector<std::string>& partes);
    void ligarLogAoVivo(bool ligar);

    PrintFlow sistema;
    std::mt19937 gerador{42};  // semente fixa: o comando "carga" é reproduzível
};
