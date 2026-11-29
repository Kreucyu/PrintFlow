#!/bin/sh
# Copia, para a pasta dos executáveis, as DLLs do MSYS2 (runtime do GCC, ICU,
# zlib...) de que eles dependem e que o windeployqt6 não copia.
# Uso (dentro do MSYS2):  sh scripts/copiar_dlls_msys2.sh build-gui
cd "$1" || exit 1
# Plugin "offscreen": usado pelo autoteste (janela desenhada sem monitor).
mkdir -p platforms
cp -u /ucrt64/share/qt6/plugins/platforms/qoffscreen.dll platforms/ 2>/dev/null
for arquivo in printflow_gui.exe printflow.exe platforms/*.dll styles/*.dll; do
    [ -e "$arquivo" ] && ldd "$arquivo"
done | grep -i '/ucrt64/' | awk '{print $3}' | sort -u | while read -r dll; do
    cp -u "$dll" .
done
exit 0
