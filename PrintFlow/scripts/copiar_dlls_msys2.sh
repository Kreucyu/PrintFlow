#!/bin/sh
# =====================================================================================================
# ARQUIVO: copiar_dlls_msys2.sh   (chamado pelo compilar_gui.bat:  sh scripts/copiar_dlls_msys2.sh build-gui)
#
# O QUE É: copia para a pasta do executável todas as DLLs do MSYS2 de que ele depende, para rodar fora
# do MSYS2. O "ldd" lista as dependências de cada .exe/.dll; ficamos só com as que vêm de /ucrt64/.
# Também copia o plugin "qoffscreen" (usado pelo --autoteste, que desenha a janela sem mostrar na tela).
# =====================================================================================================
cd "$1" || exit 1
mkdir -p platforms
cp -u /ucrt64/share/qt6/plugins/platforms/qoffscreen.dll platforms/ 2>/dev/null
for arquivo in printflow_gui.exe printflow.exe platforms/*.dll styles/*.dll; do
    [ -e "$arquivo" ] && ldd "$arquivo"
done | grep -i '/ucrt64/' | awk '{print $3}' | sort -u | while read -r dll; do
    cp -u "$dll" .
done
exit 0
