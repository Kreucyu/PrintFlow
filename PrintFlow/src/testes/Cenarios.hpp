// =====================================================================================================
// ARQUIVO: Cenarios.hpp
//
// O QUE É: o "catálogo" dos cenários de teste. Cada cenário é um teste automático que monta uma
// situação (ex.: "impressora cai no meio de um trabalho"), espera o sistema reagir e confere o
// resultado com verificações (✔/✘). São os mesmos cenários usados pelo comando "testes" da CLI e
// pelo CTest (ver CMakeLists.txt).
//
// ONDE ESTÃO OS CENÁRIOS:
//   CenariosBasicos.cpp    : fila FIFO, produtor-consumidor, semáforos, despacho, interrupção...
//   CenariosDeRobustez.cpp : falhas, DLQ, heartbeat, concorrência pesada, encerramento seguro...
//   Ferramentas.hpp/.cpp   : funções de apoio usadas por todos os cenários.
// =====================================================================================================
#pragma once

#include <iosfwd>   // só "anuncia" std::ostream (mais leve que incluir <ostream> inteiro)
#include <string>
#include <vector>

namespace cenarios {
class Verificacao;

// Um cenário: número, título, conceitos de SO que ele demonstra e a função que o executa.
struct Cenario {
    int numero = 0;
    std::string titulo;
    std::string conceitos;
    // [C++] "void (*executar)(Verificacao&)" é um PONTEIRO PARA FUNÇÃO: guarda qual função roda o
    //       cenário (≈ um campo do tipo Consumer<Verificacao> do Java / Action<Verificacao> do C#).
    void (*executar)(Verificacao&) = nullptr;
};

const std::vector<Cenario>& catalogo();   // todos os cenários, na ordem
void listar(std::ostream& saida);         // imprime a lista (comando "cenarios" da CLI)
bool executar(int numero);                // roda um cenário; true = passou
int executarTodos();                      // roda todos; devolve quantos falharam
}
