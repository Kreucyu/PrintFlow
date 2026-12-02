#!/bin/sh
# =====================================================================================================
# ARQUIVO: compilar.sh
#
# O QUE É: a versão Linux/macOS (ou MSYS2) do compilar.bat: compila a CLI e o exemplo de deadlock
# direto com o g++. "set -e" faz o script parar no primeiro erro; -pthread liga o suporte a threads.
# =====================================================================================================
set -e
cd "$(dirname "$0")"
mkdir -p build

echo "Compilando o PrintFlow..."
g++ -std=c++20 -O2 -Wall -Wextra -Isrc \
    src/main.cpp \
    src/modelos/Impressora.cpp \
    src/modelos/Processo.cpp \
    src/nucleo/Spooler.cpp \
    src/nucleo/Escalonador.cpp \
    src/nucleo/GerenciadorImpressoras.cpp \
    src/nucleo/VerificadorDeSaude.cpp \
    src/nucleo/PrintFlow.cpp \
    src/monitoramento/Monitoramento.cpp \
    src/monitoramento/Metricas.cpp \
    src/simulacao/SimulacaoDeterministica.cpp \
    src/interface/Painel.cpp \
    src/interface/InterfaceTerminal.cpp \
    src/testes/Cenarios.cpp \
    src/testes/CenariosBasicos.cpp \
    src/testes/CenariosDeRobustez.cpp \
    src/testes/Ferramentas.cpp \
    -o build/printflow -pthread

echo "Compilando o exemplo de deadlock..."
g++ -std=c++20 -O2 exemplos/deadlock_didatico.cpp -o build/deadlock_didatico -pthread

echo
echo "Pronto!"
echo "  ./build/printflow            (modo interativo)"
echo "  ./build/printflow --testes   (todos os cenários)"
echo "  ./build/deadlock_didatico    (exemplo isolado de deadlock)"
