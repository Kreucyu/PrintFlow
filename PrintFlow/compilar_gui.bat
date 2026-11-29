@echo off
REM ==========================================================================
REM  Compila o PrintFlow COM a interface grafica (Qt 6), usando o MSYS2 UCRT64.
REM  Gera em build-gui\:  printflow_gui.exe (GUI) e printflow.exe (CLI).
REM
REM  Requisito (uma vez):
REM    winget install MSYS2.MSYS2
REM    C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja"
REM
REM  A CLI sozinha continua compilando com compilar.bat (WinLibs), sem Qt.
REM ==========================================================================
chcp 65001 >nul
cd /d "%~dp0"
if "%MSYS2%"=="" set MSYS2=C:\msys64
if not exist "%MSYS2%\ucrt64\bin\g++.exe" (
    echo MSYS2 UCRT64 nao encontrado em %MSYS2%. Veja os requisitos no topo deste arquivo.
    exit /b 1
)
set PATH=%MSYS2%\ucrt64\bin;%PATH%

echo Configurando (CMake + Ninja)...
cmake -S . -B build-gui -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

echo Compilando...
cmake --build build-gui
if errorlevel 1 (
    echo.
    echo ERRO na compilacao.
    exit /b 1
)

echo Copiando as DLLs do Qt para build-gui (para rodar fora do MSYS2)...
windeployqt6 --no-translations --no-system-d3d-compiler --no-opengl-sw build-gui\printflow_gui.exe >nul
if errorlevel 1 echo Aviso: windeployqt6 falhou; a GUI ainda roda a partir deste script.
REM Bibliotecas do MSYS2 que o windeployqt nao copia (runtime do GCC, ICU, etc.)
set CHERE_INVOKING=1
set MSYSTEM=UCRT64
"%MSYS2%\usr\bin\bash.exe" -lc "sh scripts/copiar_dlls_msys2.sh build-gui"

echo.
echo Pronto!
echo   build-gui\printflow_gui.exe              (interface grafica)
echo   build-gui\printflow_gui.exe --autoteste  (teste automatico da GUI)
echo   build-gui\printflow.exe                  (CLI)
