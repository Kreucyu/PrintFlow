#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace cenarios {
class Verificacao;

struct Cenario {
    int numero = 0;
    std::string titulo;
    std::string conceitos;
    void (*executar)(Verificacao&) = nullptr;
};

const std::vector<Cenario>& catalogo();
void listar(std::ostream& saida);
bool executar(int numero);
int executarTodos();
}
