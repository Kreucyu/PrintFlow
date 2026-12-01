# 08 · Testes e cenários de demonstração

## Como executar

```sh
build/printflow --testes        # os 25 cenários; código de saída = número de cenários que falharam
build/printflow --cenario 7     # só um cenário
```
No modo interativo: `cenarios` (lista), `cenario 7`, `testes`.

Cada cenário:
* cria **objetos novos** (um `PrintFlow` ou só as peças necessárias) e não interfere no sistema do modo
  interativo;
* usa relógio rápido (1 s simulado = 2 a 50 ms reais) e heartbeat curto;
* explica cada passo (`▸`) e termina com verificações `✔`/`✘`, que mostram os valores medidos quando isso
  ajuda a entender o resultado. Os primeiros cenários também imprimem os eventos ao vivo;
* usa sempre as mesmas entradas, com semente fixa nos sorteios.

A suíte inteira levou cerca de 12 s na última validação (GCC 16.2, Windows 10).

### CTest (build com CMake)

```sh
ctest --test-dir build --output-on-failure                          # todos os testes
ctest --test-dir build -R cenario_18 --output-on-failure            # só um
ctest --test-dir build -R "cenario_(14|17|18|19|20)" --repeat until-fail:100   # 100 vezes cada
```
Cada cenário roda em um **processo separado**, com tempo máximo e um por vez (alguns medem tempo). Se um
travar, o CTest o encerra e continua. Os testes `cli_*` conferem as mensagens para opções inválidas, e
`catalogo_completo` falha se um cenário novo ficar fora do CTest. Nada disso precisa do Qt. Para não
registrar os testes, use `-DPRINTFLOW_TESTES=OFF`.

### Sanitizers (opcional, em uma pasta de build separada)

```sh
cmake -S . -B build-asan -DPRINTFLOW_GUI=OFF -DPRINTFLOW_SANITIZERS=address,undefined
cmake -S . -B build-tsan -DPRINTFLOW_GUI=OFF -DPRINTFLOW_SANITIZERS=thread
```
O build normal não muda. Os sanitizers dependem do compilador:
* **Linux (GCC ou Clang):** os dois comandos. O TSan não pode ser combinado com o ASan.
* **Windows com MSYS2:** use o ambiente **CLANG64**, só com `address,undefined`. O pacote `compiler-rt` dele
  não inclui o TSan. O **GCC** do MSYS2 não traz as bibliotecas dos sanitizers (o linker não encontra
  `-lasan`, `-ltsan` nem `-lubsan`).
* **MSVC:** só `address`.

No GCC do MSYS2 dá para usar o UBSan no modo *trap*, que não precisa de biblioteca: em vez de mostrar uma
mensagem, o programa é interrompido no primeiro comportamento indefinido detectado.
`_GLIBCXX_ASSERTIONS` também ativa verificações da biblioteca padrão, e `float-cast-overflow` detecta
conversões inválidas de `double` para inteiro:
```sh
cmake -S . -B build-ubsan -DPRINTFLOW_GUI=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DCMAKE_CXX_FLAGS=-fsanitize=undefined,float-cast-overflow -fsanitize-trap=all -D_GLIBCXX_ASSERTIONS"
```

Um sanitizer que não está disponível conta como teste **não executado**, e não como aprovado. Mesmo sem
erros nos testes repetidos, não dá para garantir que não existam condições de corrida.

## Os cenários

| # | Nome | O que faz | O que verifica | Conceito |
|---|---|---|---|---|
| 1 | Impressão normal | A (2 pág/s), 1 processo, 10 páginas | concluído; ciclo de estados; espera ≈ 0; retorno ≈ 5 s; 10 páginas | estados, relógio |
| 2 | Múltiplos processos | 4 processos × 3 trabalhos ao mesmo tempo, 1 impressora | 12 concluídos; ids únicos 1..12; ordem de conclusão = ordem de chegada | threads, exclusão mútua, FIFO |
| 3 | Múltiplas impressoras | 3 impressoras, 9 trabalhos | todas trabalham; 36 páginas no total (nada impresso duas vezes) | fila compartilhada |
| 4 | Impressora mais rápida | Lenta (1) cadastrada antes de Rapida (4) | a rápida pega o trabalho; grande→Rapida, pequeno→Lenta; o pequeno não é despachado antes | escolha × FIFO |
| 5 | Adicionar impressora | A lenta + 6 trabalhos; B adicionada no meio | B entra e conclui trabalhos | gerenciamento dinâmico |
| 6 | Remover impressora livre | A e B livres; remove B | B sai; nenhuma interrupção; A continua funcionando | ciclo de vida de thread |
| 7 | Remover impressora ocupada | A imprime 10 pág; removida no meio; B adicionada | volta como PRONTO; `interrupcoes=1`, `falhas=0`; B imprime só o que faltava; total = 10 | interrupção, checkpoint |
| 8 | Todas indisponíveis | worker sem impressoras; 5 trabalhos | 5 continuam PRONTO na fila; nenhum perdido | espera sem busy waiting |
| 9 | Recuperação | igual ao 8, depois adiciona "Nova" | todos concluídos, em ordem FIFO | variável de condição acorda o escalonador |
| 10 | Falha de worker | worker-1 cai no meio da impressão e depois volta | DEGRADED antes de OFFLINE; trabalho volta com `falhas=1`; RECOVERING → ONLINE; 24 páginas exatas | heartbeat, timeout |
| 11 | Sobrecarga | A: capacidade 5, rejeitar; B: capacidade 3, esperar | A: 5 aceitos + 3 rejeitados = 8. B: 8 aceitos, ocupação nunca > 3 | backpressure (semáforo `vagas`) |
| 12 | DLQ | 3 atolamentos seguidos (limite 3) e reenvio | vai para a DLQ com motivo e progresso; vaga liberada; reenvio conclui; 40 páginas exatas | DLQ, recuperação manual |
| 13 | Concorrência | 8 processos × 10 trabalhos, 4 impressoras, com caos (adiciona, remove, falha) | 80/80 concluídos sem travar; ids únicos; páginas = soma pedida; spool vazio | ausência de deadlock e de corrida |
| 14 | Encerramento | threads bloqueadas de 6 jeitos diferentes; chama `encerrar()` | termina em < 3 s; processos liberados; nada perdido; trabalho em impressão volta com progresso | encerramento seguro |
| 15 | Checkpoint (determinístico) | simulação sem threads, cenários A e B | 25,0/35,8/54 e 6,8/23,8/62 **exatos**; J1→A, J2→B, J3→B, J4→A, J5→A | FIFO, fórmulas |
| 16 | Checkpoint (threads reais) | o sistema completo, relógio 1 s = 50 ms | mesmos números com tolerância (±1 s médias, ±2 s total); mesma atribuição | implementação segue as regras |
| 17 | Encerramento com spool cheio | capacidade 2 e 8 produtores: passo a passo, com espera de verdade e no sistema completo | valor real de `vagas` em cada passo (8, 7, ... 0), 8 sinais, 8 baixas, motivo das rejeições e `vagas = capacidade − ocupação` no fim | semáforo, corte |
| 18 | Janelas críticas | força o corte em 4 momentos: antes do registro, entre reservar e inserir, junto com o fim da espera e com o sinal "emprestado" a outra chamada (envio e reenvio da DLQ) | nada entra depois do corte; nenhuma permissão sobra; DLQ intacta; motivo certo | atomicidade, interleavings |
| 19 | Encerramento sob carga | 20 rodadas com envios, falhas, reparos, reenvios e dois `encerrar()` ao mesmo tempo | trabalhos, ids, páginas, vagas e threads consistentes em todas as rodadas | invariantes |
| 20 | Ciclo de vida das threads | remoção graciosa, imediata e de worker durante o encerramento; `encerrar()` simultâneo; worker que cai durante uma remoção graciosa | nenhuma thread viva no retorno; ordem dos eventos; progresso preservado | join, variável de condição |
| 21 | Falhas e remoções concorrentes | falha seguida de remoção, remoção x conclusão, três ações na mesma impressora, `timeoutOffline` < `limiteDegradado` | nenhuma falha se perde; cada trabalho conclui uma vez; worker sem heartbeat não volta sozinho | disputa entre threads |
| 22 | DLQ concorrente | 8 reenvios do mesmo trabalho; spool cheio; 6 reenvios para 3 vagas | só um reenvio por trabalho; recusas preservam a DLQ e devolvem as vagas | exclusão mútua |
| 23 | Validação das entradas | limites de cada campo, abaixo, acima, NaN, infinito, estouro, frações, textos e durações enormes | o que é inválido é recusado com campo, valor e regra; os limites são aceitos | robustez |
| 24 | Log e Prometheus | pasta inexistente, destino em uso ou impossível de substituir, 8 threads exportando, encerramento durante a exportação, falhas periódicas | o arquivo anterior é preservado; sem temporários esquecidos; erros visíveis sem inundar o log | substituição segura |
| 25 | Desempates | trabalhos com o mesmo número de páginas e impressoras com a mesma velocidade | FIFO e SJF na ordem certa; a impressora de menor id vence o empate | escalonamento |

## Detalhes que valem explicar

* **Por que o cenário 2 prova o FIFO?** Com uma única impressora, a ordem de conclusão é a ordem de
  despacho. Os ids são dados dentro da região crítica na ordem de chegada. Se a conclusão sair 1, 2, 3...
  12, o despacho seguiu a ordem de chegada.
* **Por que o cenário 4 mostra o pequeno terminando antes do grande?** FIFO é ordem de **despacho**. O
  grande foi para a impressora rápida primeiro e o pequeno foi depois para a lenta. Terminar antes não é
  ultrapassar na fila.
* **Por que o cenário 10 exige exatamente 24 páginas?** Enquanto o worker está sem comunicação, a
  impressora "gasta tempo" mas não confirma páginas. Se confirmasse, a soma passaria de 24 (duplicatas).
* **Por que o cenário 13 usa semente fixa?** `std::mt19937 gerador(2026)`: os mesmos 80 trabalhos em
  toda execução. O que pode variar é a ordem exata entre threads, e as verificações não dependem disso.
* **O que o cenário 14 está provando?** Que existe um caminho de "acordar" para cada tipo de espera: semáforo
  `vagas` (processo), `cv` do processo, `cv` da impressora, semáforo `trabalhosProntos` e `cvImpressoraLivre`
  (escalonador), `cv` do verificador.
* **Como os cenários 17, 18 e 22 controlam a ordem das threads?** Com **portões**: o `Spooler` avisa quando uma
  thread chega a um ponto crítico, e o teste pode pará-la ali até liberá-la. Assim, a mesma disputa acontece
  em toda execução, sem depender de sorte ou de `sleep`. Com as outras threads paradas, o teste mede o
  semáforo de verdade: pega todas as permissões, conta e devolve.
* **Os portões podem afetar o uso normal?** Não. O gancho é de cada `Spooler`, começa vazio e só o código de
  teste em `Cenarios.cpp` pode ligá-lo. Nenhuma opção ou variável global faz isso. Toda pausa tem prazo. O
  custo no uso normal é verificar, em cada ponto, se o gancho está vazio.
* **Repetição não é determinismo.** O cenário 19 e as partes A a C do 21 repetem disputas sem controlar a
  ordem. As partes do 20 que seguram uma thread usam o ouvinte de eventos. Na disputa entre confirmar uma
  página e interromper, a garantia vem da análise da trava da impressora (doc 06).
* **E se uma thread travar num teste?** Nos cenários 17 a 22 e 24, as operações que poderiam travar rodam em
  `Tarefa`s com prazo de 10 s. Se o prazo acabar, o cenário falha e deixa os objetos dela vivos, para não
  usar memória liberada.

## Testes da interface gráfica

`build-gui\printflow_gui.exe --autoteste [--capturas <pasta>]` roda sem janela visível e usa as
**mesmas ações dos botões**. São 84 verificações (92 com as capturas) em três partes:
* **Ponte (30):** dados reais nos pacotes, eventos sem perda nesse cenário, GUI sem travar durante um comando
  demorado, 40 comandos em ordem, troca de simulação com destruição da antiga, encerramento.
* **Robustez (18):** entradas inválidas no diálogo "Novo processo", nova simulação inválida sem derrubar a
  atual, troca de simulação e fechamento durante uma remoção graciosa, reenvio duplicado e contagem separada
  dos eventos perdidos no núcleo e descartados pela GUI.
* **Janela (36):** tabelas e cartões iguais ao núcleo, indicador "Executando...", falha/recuperação de
  worker, filtros de eventos, DLQ e reenvio, página Testes rodando o cenário 15, fechamento seguro.

Na página **Testes** da GUI dá para rodar estes mesmos 25 cenários e ver a saída ao vivo. Eles rodam em
outro processo (`printflow.exe`) e não interferem na simulação da janela.

## Última validação executada (30/11/2026)

Windows 10, MSYS2 UCRT64, GCC 16.2.0, CMake 4.5.1, Ninja 1.13.2 e Qt 6.12.1:

| Teste | Antes das correções (`cd709b0`) | Depois |
|---|---|---|
| Compilação do zero (`-Wall -Wextra -pedantic`) | sem warnings | sem warnings |
| `--testes`, duas execuções seguidas | 16/16 e 16/16 | 25/25 e 25/25 |
| CTest (25 cenários, catálogo e 14 opções inválidas da CLI) | não existia | 40/40 |
| Autoteste da GUI | 66/66 | 84/84 (92/92 com capturas) |
| 100 repetições do cenário 14 | 100/100 | 100/100 |
| 100 repetições de cada cenário de 17 a 25 | não existiam | 900/900 |
| UBSan em modo *trap* + `_GLIBCXX_ASSERTIONS` | não executado | 25/25 em duas execuções e 25/25 com `float-cast-overflow` |
| `compilar.bat` (g++ do MSYS2) | não executado | sem warnings, 25/25 |
| ASan e TSan | **não executados** | **não executados** (o GCC do MSYS2 não tem as bibliotecas) |

**Os testes novos detectam os defeitos?** Em uma cópia do projeto, 20 defeitos foram colocados no código, um
por vez, como inserir um trabalho depois do corte, devolver a permissão baixada ou não esperar uma remoção. O
cenário correspondente falhou nos **20** casos. Isso mostra que eles detectam **esses** defeitos, não
qualquer erro possível.

Linux, MSVC e WinLibs não foram testados nessa validação.

## Se um cenário falhar

1. Leia a linha `✘`: ela diz o que era esperado e mostra o valor medido.
2. Rode só ele (`--cenario N`) e acompanhe os eventos impressos acima da verificação.
3. Cenários 1 e 16 medem **tempo**. Se o computador estiver muito ocupado (antivírus, compilação em
   paralelo), os atrasos do SO podem passar da tolerância. Rode de novo com a máquina livre. Se persistir,
   aumente `msReaisPorSegundoSimulado` em `configuracaoDeTeste(...)` desse cenário (relógio mais lento =
   erro relativo menor).
4. Os outros cenários verificam **contagens e estados**, não tempo. Uma falha neles indica um bug de lógica
   ou de sincronização: comece olhando o doc 05.
