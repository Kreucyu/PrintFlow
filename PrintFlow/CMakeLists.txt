# =====================================================================================================
# ARQUIVO: CMakeLists.txt
#
# O QUE É: a "receita" de compilação do projeto (≈ o pom.xml do Maven / build.gradle do Java, ou o
# .csproj do C#). O CMake lê este arquivo e gera os comandos de compilação (aqui, para o Ninja).
#
# O QUE ELE GERA:
#   printflow_nucleo  : biblioteca com o núcleo (threads, semáforos, spool...), usada pelos dois programas;
#   printflow         : a CLI (terminal);
#   printflow_gui     : a interface gráfica (só se o Qt 6 estiver instalado);
#   deadlock_didatico : o exemplo isolado de deadlock (exemplos/deadlock_didatico.cpp);
#   e os testes do CTest (os 24 cenários + testes da linha de comando).
#
# Uso típico: cmake -S . -B build -G Ninja   e depois   cmake --build build   e   ctest --test-dir build
# =====================================================================================================
cmake_minimum_required(VERSION 3.16)
project(PrintFlow LANGUAGES CXX)

# C++20, sem extensões específicas do compilador.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Sem tipo de build escolhido, compila otimizado (Release).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# [SO: THREAD] a biblioteca de threads do sistema (pthreads no MinGW/Linux).
find_package(Threads REQUIRED)

# Opcional: "sanitizers" são verificadores do compilador. O "thread" (ThreadSanitizer) detecta CONDIÇÕES
# DE CORRIDA em tempo de execução; o "address" detecta erros de memória. Ex.: -DPRINTFLOW_SANITIZERS=thread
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

# Liga todos os avisos (warnings) do compilador em cada programa.
function(printflow_avisos alvo)
    if(MSVC)
        target_compile_options(${alvo} PRIVATE /W4 /permissive- /utf-8 /EHsc)
    else()
        target_compile_options(${alvo} PRIVATE -Wall -Wextra -pedantic)
    endif()
endfunction()

# O núcleo vira uma biblioteca estática (≈ um .jar / uma .dll de classes) compartilhada pela CLI e pela GUI.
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
    src/interface/Painel.cpp
    src/testes/Cenarios.cpp
    src/testes/CenariosBasicos.cpp
    src/testes/CenariosDeRobustez.cpp
    src/testes/Ferramentas.cpp
)
target_include_directories(printflow_nucleo PUBLIC src)
target_link_libraries(printflow_nucleo PUBLIC Threads::Threads)
printflow_avisos(printflow_nucleo)

# A CLI. No Windows usa a winmm (timeBeginPeriod: timer de 1 ms, ver src/main.cpp).
add_executable(printflow
    src/main.cpp
    src/interface/InterfaceTerminal.cpp
)
target_link_libraries(printflow PRIVATE printflow_nucleo)
if(WIN32)
    target_link_libraries(printflow PRIVATE winmm)
endif()
printflow_avisos(printflow)

# [SO: DEADLOCK] o exemplo didático, independente do resto do projeto.
add_executable(deadlock_didatico exemplos/deadlock_didatico.cpp)
target_link_libraries(deadlock_didatico PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(deadlock_didatico PRIVATE /utf-8 /EHsc)
endif()

# TESTES (CTest): um teste por cenário (cenario_01 ... cenario_24). Cada um roda "printflow --cenario N"
# num processo próprio, com prazo de 180 s e um de cada vez (RUN_SERIAL), para os cenários de tempo não
# disputarem a CPU entre si. Depois vêm os testes que conferem as mensagens de erro da linha de comando.
option(PRINTFLOW_TESTES "Registrar os testes no CTest" ON)
if(PRINTFLOW_TESTES)
    enable_testing()
    set(PRINTFLOW_ULTIMO_CENARIO 24)
    foreach(numero RANGE 1 ${PRINTFLOW_ULTIMO_CENARIO})
        set(nome ${numero})
        if(numero LESS 10)
            set(nome "0${numero}")
        endif()
        add_test(NAME cenario_${nome} COMMAND printflow --sem-cores --cenario ${numero})
        set_tests_properties(cenario_${nome} PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    endforeach()

    math(EXPR PRINTFLOW_CENARIO_INEXISTENTE "${PRINTFLOW_ULTIMO_CENARIO} + 1")
    add_test(NAME catalogo_completo COMMAND printflow --sem-cores --cenario ${PRINTFLOW_CENARIO_INEXISTENTE})
    set_tests_properties(catalogo_completo PROPERTIES TIMEOUT 30
        PASS_REGULAR_EXPRESSION "Cenário ${PRINTFLOW_CENARIO_INEXISTENTE} não existe")

    function(printflow_teste_cli nome esperado)
        add_test(NAME cli_${nome} COMMAND printflow ${ARGN})
        set_tests_properties(cli_${nome} PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "${esperado}")
    endfunction()
    printflow_teste_cli(cenario_zero "Cenário 0 não existe" --cenario 0)
    printflow_teste_cli(cenario_fracao "valor inválido para --cenario: '1.5'" --cenario 1.5)
    printflow_teste_cli(capacidade_com_sobra "valor inválido para --capacidade: '10abc'" --capacidade 10abc)
    printflow_teste_cli(capacidade_estouro "valor inválido para --capacidade: '99999999999'" --capacidade 99999999999)
    printflow_teste_cli(limite_fracao "valor inválido para --limite-falhas: '2.5'" --limite-falhas 2.5)
    printflow_teste_cli(relogio_nan "valor inválido para --ms-por-segundo: 'nan'" --ms-por-segundo nan)
    printflow_teste_cli(timeout_estouro "valor inválido para --timeout: '1e999'" --timeout 1e999)
    printflow_teste_cli(capacidade_zero "capacidadeDoSpool: recebido 0. use um inteiro de 1 a 100000" --capacidade 0)
    printflow_teste_cli(capacidade_acima "capacidadeDoSpool: recebido 100001. use um inteiro" --capacidade 100001)
    printflow_teste_cli(espera_negativa "esperaMaximaPorVaga: recebido -1. use um número" --espera-vaga -1)
    printflow_teste_cli(opcao_desconhecida "opção desconhecida: --xyz" --xyz)
    printflow_teste_cli(valor_faltando "faltou o valor de --log" --log)
    printflow_teste_cli(log_invalido "não foi possível abrir o arquivo de log" --log pasta_que_nao_existe/eventos.log)
    printflow_teste_cli(prometheus_invalido "não foi possível exportar as métricas"
        --prometheus pasta_que_nao_existe/metricas.prom)
endif()

# A GUI (Qt 6). AUTOMOC roda o "moc" do Qt, que gera o código dos sinais e slots (Q_OBJECT).
# WIN32 = programa de janela (sem console). Se o Qt não for encontrado, compila só a CLI.
option(PRINTFLOW_GUI "Compilar a interface gráfica (requer Qt 6 Widgets)" ON)
if(PRINTFLOW_GUI)
    find_package(Qt6 6.2 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_executable(printflow_gui WIN32
            src/gui/main_gui.cpp
            src/gui/Coletor.cpp
            src/gui/Executor.cpp
            src/gui/PonteNucleo.cpp
            src/gui/JanelaPrincipal.cpp
            src/gui/Tema.cpp
            src/gui/Historico.cpp
            src/gui/componentes/CartaoMetrica.cpp
            src/gui/componentes/ListaDeNumeros.cpp
            src/gui/componentes/Graficos.cpp
            src/gui/componentes/FaixaDaFila.cpp
            src/gui/componentes/Tabela.cpp
            src/gui/componentes/PainelDetalhes.cpp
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
