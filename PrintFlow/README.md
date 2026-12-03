# PrintFlow — Simulador de Spooling de Impressão

Projeto acadêmico de **Sistemas Operacionais** em **C++20**, só com a biblioteca padrão.

Processos (threads) enviam arquivos para uma **fila única** (o spool). Um **escalonador** distribui os
trabalhos, em ordem de chegada (FIFO), para a **impressora livre mais rápida**. Impressoras e
*workers* entram e saem com a simulação rodando, e nenhum trabalho se perde. Tudo é observado por uma
camada de **monitoramento** (eventos, métricas, painel e exportação no formato Prometheus).

> O PrintFlow **não é** um sistema operacional. É um simulador que reproduz mecanismos estudados na
> disciplina: spooling, threads, semáforos, exclusão mútua, produtor-consumidor, interrupções,
> escalonamento FIFO e prevenção de deadlock.

```
 Processos ──> Spooler (fila única) ──> Escalonador ──> Impressoras (dentro de Workers)
 (produtores)   2 semáforos + mutex      FIFO + mais rápida     threads, página por página
                                                       ^
                             VerificadorDeSaude (heartbeat dos workers)
 Todos ──eventos──> Monitoramento ──> Painel no terminal / arquivo Prometheus
```

---

## 1. Como compilar

Requisito: compilador com **C++20** (GCC 11+, Clang 14+ ou Visual Studio 2019 16.10+/2022).

**Windows, sem CMake (o mais simples):**
```bat
compilar.bat
```
Se não tiver g++: `winget install BrechtSanders.WinLibs.POSIX.UCRT` (depois abra um terminal novo).

**Linux / macOS:**
```sh
sh compilar.sh
```

**Com CMake (qualquer sistema):**
```sh
cmake -S . -B build
cmake --build build --config Release
```

O executável fica em `build/printflow` (ou `build\printflow.exe`). Com CMake, os testes também rodam pelo
CTest (`ctest --test-dir build --output-on-failure`). Detalhes e sanitizers em [docs/08](docs/08_testes.md).

**Interface gráfica (Qt 6, opcional):** veja [docs/14](docs/14_interface_grafica.md). Resumo no Windows:
```bat
winget install MSYS2.MSYS2
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja"
compilar_gui.bat
build-gui\printflow_gui.exe
```
A pasta `build-gui` sai com todas as DLLs e roda em outro Windows sem instalar nada. Se o Qt não estiver
instalado, o CMake compila só a CLI. O `winget install` acima instala **sem perguntar**; para ver o
assistente de instalação, acrescente `--interactive --scope user`.

## 2. Como usar

| Comando | O que faz |
|---|---|
| `build/printflow` | modo interativo |
| `build/printflow --testes` | executa os 24 cenários (código de saída = nº de falhas) |
| `build/printflow --cenario 7` | executa um cenário |
| `build/printflow --ajuda` | todas as opções (velocidade do relógio, capacidade, etc.) |

Valores inválidos (`1.5` onde se pede um inteiro, `10abc`, `nan`, fora da faixa...) são recusados com uma
mensagem e código de saída **2**. Se o log ou o arquivo do Prometheus pedido não puder ser gravado, o
programa avisa e sai com código **3**, em vez de rodar sem ele. Os limites estão em
[docs/06](docs/06_falhas_e_recuperacao.md#5-validação-das-entradas).

No modo interativo, para uma primeira olhada:

```
printflow> demo          (monta 2 workers, 3 impressoras e 3 processos)
printflow> monitor 20    (painel ao vivo por 20 segundos)
printflow> ajuda         (todos os comandos)
```

Comandos principais:

| Categoria | Comandos |
|---|---|
| Ver | `painel`, `monitor [s]`, `fila`, `impressoras`, `workers`, `processos`, `dlq`, `eventos [n]`, `metricas`, `relatorio`, `prometheus [arquivo]` |
| Processos | `imprimir <arquivo> <páginas>`, `processo <nome> <arq:pág> ...`, `carga <processos> <trabalhos>` |
| Impressoras | `add-impressora <nome> <pág/s> [worker]`, `rm-impressora <id> [graciosa]`, `falhar-impressora <id>`, `reparar-impressora <id>` |
| Workers | `add-worker [nome]`, `rm-worker <id>`, `falhar-worker <id>`, `recuperar-worker <id>` |
| Recuperação | `reenviar <idTrabalho>` (tira da DLQ) |
| Testes | `demo`, `cenarios`, `cenario <n>`, `testes` |
| Sistema | `log on/off`, `monitoramento on/off`, `config`, `sair` |

## 3. Estrutura

```
PrintFlow/
├── CMakeLists.txt · compilar.bat · compilar.sh · compilar_gui.bat
├── src/
│   ├── main.cpp                       argumentos e ajustes de plataforma
│   ├── modelos/                       as "coisas" do domínio
│   │   ├── TrabalhoImpressao.hpp      o job (analogia com o PCB) e seus estados
│   │   ├── Impressora.hpp/.cpp        dispositivo lento; 1 thread por impressora
│   │   ├── Worker.hpp                 nó simulado que agrupa impressoras
│   │   └── Processo.hpp/.cpp          cliente/produtor; 1 thread por processo
│   ├── nucleo/                        o coração do sistema
│   │   ├── Spooler.hpp/.cpp           fila única + semáforos (produtor-consumidor)
│   │   ├── Escalonador.hpp/.cpp       FIFO + impressora mais rápida (1 thread)
│   │   ├── GerenciadorImpressoras.*   registro de workers/impressoras, entrada e saída
│   │   ├── VerificadorDeSaude.*       heartbeat dos workers (1 thread)
│   │   ├── PrintFlow.hpp/.cpp         o "Core": monta, inicia e encerra tudo
│   │   ├── Validacao.hpp              regras e limites das entradas (CLI, GUI e núcleo)
│   │   ├── Configuracao.hpp · Relogio.hpp · Formatacao.hpp
│   ├── monitoramento/                 observabilidade
│   │   ├── Monitoramento.*            eventos (log) e contadores
│   │   ├── Relatorio.hpp              fórmulas de espera/retorno/tempo total
│   │   └── Metricas.*                 métricas + exportação Prometheus
│   ├── simulacao/SimulacaoDeterministica.*   valida os tempos esperados sem threads
│   ├── interface/                     terminal (InterfaceTerminal) e desenho (Painel)
│   ├── testes/                        os 24 cenários de teste/demonstração (básicos 1-16, robustez 17-24)
│   └── gui/                           interface gráfica Qt 6 (ponte Coletor/Executor, páginas, tema)
├── exemplos/deadlock_didatico.cpp     deadlock de verdade, ISOLADO do sistema
├── dashboards/                        Prometheus/Grafana (opcional)
└── docs/                              documentação de estudo (comece pelo 01)
```

## 4. Documentação (ordem sugerida de leitura)

| # | Documento | Para quê |
|---|---|---|
| 01 | [Análise de requisitos e decisões](docs/01_analise_de_requisitos.md) | o que é obrigatório, o que foi acrescentado/descartado e por quê |
| 02 | [Arquitetura](docs/02_arquitetura.md) | componentes, threads, mapa de dependências real |
| 03 | [Classes, uma a uma](docs/03_classes.md) | responsabilidade, atributos, métodos, quem chama, o que quebra |
| 04 | [Fluxo de execução](docs/04_fluxo_de_execucao.md) | a vida de um trabalho, passo a passo, com remoção e falhas |
| 05 | [Sincronização](docs/05_sincronizacao.md) | semáforos, mutexes, variáveis de condição, deadlock |
| 06 | [Falhas e recuperação](docs/06_falhas_e_recuperacao.md) | os 7 cenários de falha, DLQ, backpressure, "pelo menos uma vez" |
| 07 | [Métricas e observabilidade](docs/07_metricas_e_observabilidade.md) | relógio, fórmulas, validação dos tempos, Prometheus |
| 08 | [Testes](docs/08_testes.md) | os 24 cenários, o CTest, os sanitizers e o que cada teste verifica |
| 09 | [Se eu modificar isso, o que acontece?](docs/09_se_eu_modificar_isso.md) | impacto real de alterações |
| 10 | [Roteiro de apresentação](docs/10_roteiro_de_apresentacao.md) | o que mostrar, executar e explicar |
| 11 | [Perguntas do professor](docs/11_perguntas_e_respostas.md) | 43 perguntas com respostas |
| 12 | [Plano de estudo de 2 dias](docs/12_plano_de_estudo.md) | roteiro e exercícios para cada integrante |
| 13 | [Relação com a disciplina](docs/13_relacao_com_a_disciplina.md) | teoria × implementação |
| 14 | [Interface gráfica](docs/14_interface_grafica.md) | GUI Qt 6: arquitetura, threads, comunicação com o núcleo, validação |

## 5. Validação dos tempos

O exemplo de referência da especificação (J1=30, J2=2, J3=60, J4=4, J5=12 páginas, chegando juntos):

| Impressoras | Espera média | Retorno médio | Tempo total |
|---|---|---|---|
| A (2 pág/s) | 25,0 | 35,8 | 54 |
| A (2 pág/s) e B (1 pág/s) | 6,8 | 23,8 | 62 |

* **Cenário 15**: simulação determinística (sem threads), com as mesmas regras do escalonador. Reproduz os números **exatamente**.
* **Cenário 16**: o sistema real, com threads e relógio acelerado. Reproduz os números com pequena diferença (milissegundos do SO), dentro de uma tolerância documentada.

Os detalhes estão em [docs/07](docs/07_metricas_e_observabilidade.md).
