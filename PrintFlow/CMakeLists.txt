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
