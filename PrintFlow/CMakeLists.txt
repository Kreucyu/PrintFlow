cmake_minimum_required(VERSION 3.16)
project(PrintFlow LANGUAGES CXX)

# C++20 puro, sem extensões do compilador.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

# Sanitizers (opcional; vazio = build normal). Use uma pasta de build separada:
#   cmake -S . -B build-asan -DPRINTFLOW_SANITIZERS=address,undefined
# Combinações: "address,undefined" ou "thread" (TSan não combina com ASan).
# Exige suporte do compilador: GCC/Clang no Linux; Clang (CLANG64) no MSYS2 para
# address/undefined. O GCC do MSYS2 não traz essas bibliotecas. No MSVC, só "address".
set(PRINTFLOW_SANITIZERS "" CACHE STRING "Sanitizers: address,undefined ou thread (vazio = nenhum)")
if(PRINTFLOW_SANITIZERS)
    if(PRINTFLOW_SANITIZERS MATCHES "thread" AND PRINTFLOW_SANITIZERS MATCHES "address")
        message(FATAL_ERROR "PRINTFLOW_SANITIZERS: 'thread' não pode ser combinado com 'address'.")
    endif()
    if(MSVC)
        if(NOT PRINTFLOW_SANITIZERS STREQUAL "address")
            message(FATAL_ERROR "PRINTFLOW_SANITIZERS: o MSVC só aceita 'address'.")
        endif()
        add_compile_options(/fsanitize=address)
    else()
        add_compile_options(-fsanitize=${PRINTFLOW_SANITIZERS} -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=${PRINTFLOW_SANITIZERS})
    endif()
endif()

function(printflow_avisos alvo)
    if(MSVC)
        target_compile_options(${alvo} PRIVATE /W4 /permissive- /utf-8 /EHsc)
    else()
        target_compile_options(${alvo} PRIVATE -Wall -Wextra -pedantic)
    endif()
endfunction()

# -----------------------------------------------------------------------------
# Núcleo: biblioteca usada pela CLI e pela GUI (o simulador de verdade).
# -----------------------------------------------------------------------------
add_library(printflow_nucleo STATIC
    src/modelos/Impressora.cpp
    src/modelos/Processo.cpp
    src/nucleo/Spooler.cpp
    src/nucleo/Escalonador.cpp
    src/nucleo/GerenciadorImpressoras.cpp
    src/nucleo/VerificadorDeSaude.cpp
    src/nucleo/PrintFlow.cpp
    src/monitoramento/Monitoramento.cpp
    src/monitoramento/Metricas.cpp
    src/simulacao/SimulacaoDeterministica.cpp
    src/interface/Painel.cpp          # usado pelos cenários de teste
    src/testes/Cenarios.cpp
)
target_include_directories(printflow_nucleo PUBLIC src)
target_link_libraries(printflow_nucleo PUBLIC Threads::Threads)
printflow_avisos(printflow_nucleo)

# -----------------------------------------------------------------------------
# CLI (modo terminal) — igual a antes.
# -----------------------------------------------------------------------------
add_executable(printflow
    src/main.cpp
    src/interface/InterfaceTerminal.cpp
)
target_link_libraries(printflow PRIVATE printflow_nucleo)
if(WIN32)
    target_link_libraries(printflow PRIVATE winmm)  # timeBeginPeriod
endif()
printflow_avisos(printflow)

# Exemplo isolado de deadlock (não faz parte do PrintFlow).
add_executable(deadlock_didatico exemplos/deadlock_didatico.cpp)
target_link_libraries(deadlock_didatico PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(deadlock_didatico PRIVATE /utf-8 /EHsc)
endif()

# -----------------------------------------------------------------------------
# Testes (CTest). Cada cenário é um teste separado, em um processo separado e
# com tempo máximo. Não precisam do Qt. Na pasta de build:
#   ctest --output-on-failure            todos
#   ctest -R cenario_18                  só um (uma parte do nome basta)
#   ctest -R cenario_18 --repeat until-fail:100
# Ao criar um cenário em Cenarios.cpp, atualize PRINTFLOW_ULTIMO_CENARIO (o teste
# "catalogo_completo" falha se você esquecer).
# -----------------------------------------------------------------------------
option(PRINTFLOW_TESTES "Registrar os testes no CTest" ON)
if(PRINTFLOW_TESTES)
    enable_testing()
    set(PRINTFLOW_ULTIMO_CENARIO 25)
    foreach(numero RANGE 1 ${PRINTFLOW_ULTIMO_CENARIO})
        set(nome ${numero})
        if(numero LESS 10)
            set(nome "0${numero}")
        endif()
        add_test(NAME cenario_${nome} COMMAND printflow --sem-cores --cenario ${numero})
        # Um por vez: vários cenários medem tempo e falhariam se disputassem a CPU.
        set_tests_properties(cenario_${nome} PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    endforeach()

    math(EXPR PRINTFLOW_CENARIO_INEXISTENTE "${PRINTFLOW_ULTIMO_CENARIO} + 1")
    add_test(NAME catalogo_completo COMMAND printflow --sem-cores --cenario ${PRINTFLOW_CENARIO_INEXISTENTE})
    set_tests_properties(catalogo_completo PROPERTIES TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Cenário ${PRINTFLOW_CENARIO_INEXISTENTE} não existe")

    # Opções inválidas da CLI: cada uma precisa ser recusada com uma mensagem clara.
    # 'esperado' é uma expressão regular procurada na saída. O '.' no lugar do ';'
    # é de propósito: para o CTest, ';' separaria a expressão em duas.
    function(printflow_teste_cli nome esperado)
        add_test(NAME cli_${nome} COMMAND printflow ${ARGN})
        set_tests_properties(cli_${nome} PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "${esperado}")
    endfunction()
    printflow_teste_cli(cenario_fracao "--cenario: '1.5'. use um inteiro" --cenario 1.5)
    printflow_teste_cli(cenario_zero "--cenario: recebido 0. use um inteiro" --cenario 0)
    printflow_teste_cli(capacidade_com_sobra "--capacidade: '10abc'. use um inteiro de 1 a 100000" --capacidade 10abc)
    printflow_teste_cli(capacidade_zero "--capacidade: recebido 0. use um inteiro de 1 a 100000" --capacidade 0)
    printflow_teste_cli(capacidade_acima "--capacidade: recebido 100001. use um inteiro" --capacidade 100001)
    printflow_teste_cli(capacidade_estouro "--capacidade: '99999999999'. use um inteiro" --capacidade 99999999999)
    printflow_teste_cli(limite_fracao "--limite-falhas: '2.5'. use um inteiro" --limite-falhas 2.5)
    printflow_teste_cli(relogio_nan "--ms-por-segundo: 'nan'. use um número" --ms-por-segundo nan)
    printflow_teste_cli(relogio_inf "--ms-por-segundo: 'inf'. use um número" --ms-por-segundo inf)
    printflow_teste_cli(espera_negativa "--espera-vaga: recebido -1. use um número" --espera-vaga -1)
    printflow_teste_cli(timeout_estouro "--timeout: '1e999'. use um número" --timeout 1e999)
    printflow_teste_cli(valor_faltando "faltou o valor de --log" --log)
    printflow_teste_cli(log_invalido "não foi possível abrir o arquivo de log" --log pasta_que_nao_existe/eventos.log)
    printflow_teste_cli(prometheus_invalido "não foi possível exportar as métricas"
        --prometheus pasta_que_nao_existe/metricas.prom)
endif()

# -----------------------------------------------------------------------------
# GUI (Qt 6 Widgets) — só é compilada se o Qt 6 for encontrado.
# -----------------------------------------------------------------------------
option(PRINTFLOW_GUI "Compilar a interface gráfica (requer Qt 6 Widgets)" ON)
if(PRINTFLOW_GUI)
    find_package(Qt6 6.2 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_executable(printflow_gui WIN32
            src/gui/main_gui.cpp
            # Ponte entre a GUI e o núcleo (threads Coletor e Executor)
            src/gui/Coletor.cpp
            src/gui/Executor.cpp
            src/gui/PonteNucleo.cpp
            # Janela, tema e histórico de amostras
            src/gui/JanelaPrincipal.cpp
            src/gui/Tema.cpp
            src/gui/Historico.cpp
            # Componentes visuais
            src/gui/componentes/CartaoMetrica.cpp
            src/gui/componentes/Graficos.cpp
            src/gui/componentes/FaixaDaFila.cpp
            src/gui/componentes/Tabela.cpp
            src/gui/componentes/PainelDetalhes.cpp
            # Páginas e diálogos
            src/gui/paginas/Pagina.cpp
            src/gui/paginas/PaginaDashboard.cpp
            src/gui/paginas/PaginaImpressoras.cpp
            src/gui/paginas/PaginaWorkers.cpp
            src/gui/paginas/PaginaSpool.cpp
            src/gui/paginas/PaginaTrabalhos.cpp
            src/gui/paginas/PaginaDLQ.cpp
            src/gui/paginas/PaginaEventos.cpp
            src/gui/paginas/PaginaTestes.cpp
            src/gui/dialogos/Dialogos.cpp
            # Teste automático da GUI
            src/gui/Autoteste.cpp
        )
        set_target_properties(printflow_gui PROPERTIES AUTOMOC ON)
        target_link_libraries(printflow_gui PRIVATE printflow_nucleo Qt6::Widgets)
        if(WIN32)
            target_link_libraries(printflow_gui PRIVATE winmm)
        endif()
        printflow_avisos(printflow_gui)
    else()
        message(STATUS "Qt 6 não encontrado: compilando só a CLI (use -DPRINTFLOW_GUI=OFF para silenciar).")
    endif()
endif()
