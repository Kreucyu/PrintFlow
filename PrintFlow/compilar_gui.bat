@echo off
rem =====================================================================================================
rem ARQUIVO: compilar_gui.bat
rem
rem O QUE E: compila tudo (CLI + GUI) com CMake + Ninja usando o MSYS2 UCRT64 (que tem o Qt 6).
rem Passos: 1) configura (cmake -S . -B build-gui); 2) compila (cmake --build); 3) copia as DLLs do Qt
rem e do MSYS2 para a pasta build-gui, para o printflow_gui.exe rodar fora do MSYS2.
rem (Comentarios sem acentos de proposito: o cmd do Windows le este arquivo antes do chcp.)
rem =====================================================================================================
chcp 65001 >nul
cd /d "%~dp0"
if "%MSYS2%"=="" set MSYS2=C:\msys64
if not exist "%MSYS2%\ucrt64\bin\g++.exe" (
    echo MSYS2 UCRT64 nao encontrado em %MSYS2%. Veja os requisitos no README.md.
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
set CHERE_INVOKING=1
set MSYSTEM=UCRT64
"%MSYS2%\usr\bin\bash.exe" -lc "sh scripts/copiar_dlls_msys2.sh build-gui"

echo.
echo Pronto!
echo   build-gui\printflow_gui.exe              (interface grafica)
echo   build-gui\printflow_gui.exe --autoteste  (teste automatico da GUI)
echo   build-gui\printflow.exe                  (CLI)
