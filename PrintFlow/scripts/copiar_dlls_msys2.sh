#!/bin/sh
cd "$1" || exit 1
mkdir -p platforms
cp -u /ucrt64/share/qt6/plugins/platforms/qoffscreen.dll platforms/ 2>/dev/null
for arquivo in printflow_gui.exe printflow.exe platforms/*.dll styles/*.dll; do
    [ -e "$arquivo" ] && ldd "$arquivo"
done | grep -i '/ucrt64/' | awk '{print $3}' | sort -u | while read -r dll; do
    cp -u "$dll" .
done
exit 0
