# PrintFlow — Simulador de Spooling de Impressão

Trabalho da disciplina de Sistemas Operacionais: um simulador de spooling de impressão em C++20, com
interface gráfica em Qt 6. Processos (threads) enviam trabalhos para uma fila única protegida por
semáforos e mutex, e um escalonador FIFO entrega cada trabalho à impressora livre mais rápida.

**Autores:** Elcio Wippel, Jonathan Luiz e Felipe Grochovski

## Como rodar (Windows)

A pasta `executavel/` já tem tudo o que é preciso; não é necessário instalar nada.

- **Interface gráfica:** abra `executavel\printflow_gui.exe`.
- **Terminal (CLI):** abra `executavel\printflow.exe`. Digite `demo` para montar um exemplo,
  `monitor 20` para ver o painel ao vivo, `ajuda` para ver todos os comandos e `sair` para encerrar.
- **Testes:** os 24 cenários rodam na página *Testes* da interface gráfica ou, em um terminal, com
  `executavel\printflow.exe --testes`.

## Como compilar (opcional)

Com o MSYS2 instalado em `C:\msys64` (`winget install MSYS2.MSYS2`):

```bat
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja"
PrintFlow\compilar_gui.bat
```

Os executáveis saem em `PrintFlow\build-gui\`. Para compilar só a CLI, sem Qt: `PrintFlow\compilar.bat`
(Windows, precisa do g++) ou `sh PrintFlow/compilar.sh` (Linux).
