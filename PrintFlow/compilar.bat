@echo off
REM ==========================================================================
REM  Compila o PrintFlow no Windows SEM CMake.
REM  Requisito: g++ com suporte a C++20 no PATH (GCC 11 ou mais novo),
REM  por exemplo WinLibs:  winget install BrechtSanders.WinLibs.POSIX.UCRT
REM ==========================================================================
chcp 65001 >nul
cd /d "%~dp0"
if not exist build mkdir build

echo Compilando o PrintFlow...
g++ -std=c++20 -O2 -Wall -Wextra -Isrc ^
    src\main.cpp ^
    src\modelos\Impressora.cpp ^
    src\modelos\Processo.cpp ^
    src\nucleo\Spooler.cpp ^
    src\nucleo\Escalonador.cpp ^
    src\nucleo\GerenciadorImpressoras.cpp ^
    src\nucleo\VerificadorDeSaude.cpp ^
    src\nucleo\PrintFlow.cpp ^
    src\monitoramento\Monitoramento.cpp ^
    src\monitoramento\Metricas.cpp ^
    src\simulacao\SimulacaoDeterministica.cpp ^
    src\interface\Painel.cpp ^
    src\interface\InterfaceTerminal.cpp ^
    src\testes\Cenarios.cpp ^
    -o build\printflow.exe -static -pthread -lwinmm
if errorlevel 1 (
    echo.
    echo ERRO na compilacao do PrintFlow.
    exit /b 1
)

echo Compilando o exemplo de deadlock...
g++ -std=c++20 -O2 exemplos\deadlock_didatico.cpp -o build\deadlock_didatico.exe -static -pthread
if errorlevel 1 (
    echo.
    echo ERRO na compilacao do exemplo de deadlock.
    exit /b 1
)

echo.
echo Pronto!
echo   build\printflow.exe            (modo interativo)
echo   build\printflow.exe --testes   (todos os cenarios)
echo   build\deadlock_didatico.exe    (exemplo isolado de deadlock)
