#pragma once
// =============================================================================
// Cenarios — testes e demonstrações reproduzíveis.
//
// Cada cenário:
//   - cria um PrintFlow NOVO (não mexe no sistema do modo interativo);
//   - usa um relógio rápido para não demorar;
//   - mostra os eventos ao vivo, explica o que está fazendo (▸) e
//   - termina com verificações automáticas (✔ passou / ✘ falhou).
//
// Uso:  printflow --testes        (todos, código de saída = nº de falhas)
//       printflow --cenario 7     (só um)
//       no modo interativo: "cenarios", "cenario 7", "testes"
// =============================================================================
#include <ostream>
#include <string>
#include <vector>

namespace cenarios {

// Número, título e conceitos de cada cenário (a GUI usa para montar a lista).
struct InfoDoCenario {
    int numero = 0;
    std::string titulo;
    std::string conceitos;
};

std::vector<InfoDoCenario> informacoes();
int quantidade();
void listar(std::ostream& saida);
bool executar(int numero);  // true = todas as verificações passaram
int executarTodos();        // devolve quantos cenários falharam

}  // namespace cenarios
