# 08 · Testes e cenários de demonstração

## Como executar

| Comando | O que faz |
|---|---|
| `build/printflow --testes` | os 24 cenários; código de saída = número de cenários que falharam |
| `build/printflow --cenario 7` | só um cenário |

No modo interativo: `cenarios` (lista), `cenario 7`, `testes`.

Cada cenário:
* cria **objetos novos** (um `PrintFlow` ou só um `Spooler`) e não interfere no sistema do modo
  interativo;
* tem um prazo de **60 s**. Se passar disso, o programa escreve `RESULTADO: FALHOU (o cenário travou)` e
  termina na hora com código 1: um deadlock vira uma falha visível, e não um programa parado;
* usa relógio rápido (1 s simulado = 2 a 50 ms reais) e heartbeat curto;
* explica cada passo (`▸`) e termina com verificações `✔`/`✘`, que mostram os valores medidos quando isso
  ajuda a entender o resultado. Os primeiros cenários também imprimem os eventos ao vivo;
* usa sempre as mesmas entradas, com semente fixa nos sorteios.

A suíte inteira levou cerca de 11 s na última validação (GCC 16.2, Windows 10).

### CTest (build com CMake)

* todos os testes: `ctest --test-dir build --output-on-failure`
* só um: `ctest --test-dir build -R cenario_18 --output-on-failure`
* 100 vezes cada: `ctest --test-dir build -R "cenario_(14|17|18|19|20|21)" --repeat until-fail:100`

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
| 7 | Remover impressora ocupada | A imprime 10 pág; removida no meio; B adicionada | volta como PRONTO; `interrupcoes=1`, `falhas=0`; B imprime só o que faltava; total = 10 | interrupção, progresso salvo por página |
| 8 | Todas indisponíveis | worker sem impressoras; 5 trabalhos | 5 continuam PRONTO na fila; nenhum perdido | espera sem busy waiting |
| 9 | Recuperação | igual ao 8, depois adiciona "Nova" | todos concluídos, em ordem FIFO | variável de condição acorda o escalonador |
| 10 | Falha de worker | worker-1 cai no meio da impressão e depois volta | DEGRADED antes de OFFLINE; trabalho volta com `falhas=1`; RECOVERING → ONLINE; 24 páginas exatas | heartbeat, timeout |
| 11 | Sobrecarga | A: capacidade 5, rejeitar; B: capacidade 3, esperar | A: 5 aceitos + 3 rejeitados = 8. B: 8 aceitos, ocupação nunca > 3 | backpressure (semáforo `vagas`) |
| 12 | DLQ | 3 atolamentos seguidos (limite 3) e reenvio | vai para a DLQ com motivo e progresso; vaga liberada; reenvio conclui; 40 páginas exatas | DLQ, recuperação manual |
| 13 | Concorrência | 8 processos × 10 trabalhos, 4 impressoras, com caos (adiciona, remove, falha) | 80/80 concluídos sem travar; ids únicos; páginas = soma pedida; spool vazio | ausência de deadlock e de corrida |
| 14 | Encerramento | threads bloqueadas de 6 jeitos diferentes; chama `encerrar()` | termina em < 3 s; processos liberados; nada perdido; trabalho em impressão volta com progresso | encerramento seguro |
| 15 | Tempos esperados (determinístico) | simulação sem threads, cenários A e B | 25,0/35,8/54 e 6,8/23,8/62 **exatos**; J1→A, J2→B, J3→B, J4→A, J5→A | FIFO, fórmulas |
| 16 | Tempos esperados (threads reais) | o sistema completo, relógio 1 s = 50 ms | mesmos números com tolerância (±1 s médias, ±2 s total); mesma atribuição | implementação segue as regras |
| 17 | Encerramento com spool cheio | A: capacidade 3, 8 produtores e nenhuma impressora. B: 100 vezes, 8 threads enviando sem parar enquanto o `Spooler` encerra | A: os 5 bloqueados desistem em < 3 s com o motivo certo, os 3 aceitos ficam na fila e depois nada é aceito. B: a fila não cresce depois de `encerrar()` | semáforo, corte |
| 18 | Encerramento sob carga | 20 rodadas com envios, conclusões, falhas, reparos e reenvios da DLQ, encerrando em momentos diferentes | trabalhos, ids, páginas, ocupação e processos consistentes em todas as rodadas | invariantes |
| 19 | Ciclo de vida das threads | `encerrar()` durante uma remoção graciosa; 4 `encerrar()` ao mesmo tempo; worker que cai durante uma remoção graciosa | o encerramento interrompe a remoção e só termina depois que o trabalho volta à fila; todas as chamadas esperam o fim; progresso preservado | join, variável de condição |
| 20 | Falhas e remoções concorrentes | falha seguida de remoção, remoção x conclusão, quatro threads na mesma impressora, `timeoutOffline` < `limiteDegradado` | nenhuma falha se perde; cada trabalho conclui uma vez; cada impressora é removida uma vez; worker sem heartbeat não volta sozinho | disputa entre threads |
| 21 | Vagas e reenvios da DLQ | 8 reenvios do mesmo trabalho; spool cheio; 6 reenvios para 3 vagas; trabalho interrompido; reenvio depois do encerramento | só um reenvio por trabalho; recusas preservam a DLQ; enchendo o spool até recusar, sobram exatamente as vagas esperadas | exclusão mútua, semáforo |
| 22 | Validação das entradas | limites de cada campo, abaixo, acima, NaN, infinito, estouro, frações, textos e durações enormes | o que é inválido é recusado; os limites são aceitos; o sistema não é criado com configuração inválida | robustez |
| 23 | Log e Prometheus | pasta inexistente, destino impossível de substituir, 8 threads exportando para o mesmo arquivo, falhas periódicas, encerramento | `iniciar()` falha com o motivo; nada é destruído; sem temporários esquecidos; só a primeira falha seguida vira evento; a última exportação acontece depois do encerramento | substituição segura |
| 24 | Ordem da fila e desempates | trabalhos com o mesmo número de páginas, um trabalho interrompido, impressoras com a mesma velocidade | FIFO e SJF na ordem certa; o interrompido volta à frente dos mais novos; a impressora de menor id vence o empate | escalonamento |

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
* **Os cenários controlam a ordem das threads?** Não. O núcleo não tem nenhum código que exista só para os
  testes. Os cenários de robustez repetem as disputas muitas vezes (100 encerramentos no 17, 20 rodadas no
  18, 30 e 40 no 20) e conferem o resultado pelo lado de fora: contagens, ids, páginas e as vagas que
  sobraram, medidas enchendo o spool até ele recusar (cenário 21).
* **Repetição não é prova.** Uma disputa que deu certo 100 vezes pode dar errado na 101ª. A garantia vem da
  análise das travas e dos semáforos (doc 05); os testes mostram que a implementação se comporta como a
  análise diz nos casos que eles exercitam.
* **Como o cenário 19 prova que o encerramento espera uma remoção graciosa?** O ouvinte de eventos atrasa
  em 300 ms a devolução do trabalho interrompido. Se `encerrar()` não esperasse essa impressora, o evento
  "encerrado" sairia com "0 preservado(s) na fila"; o cenário exige "1 preservado(s) na fila".

## Testes da interface gráfica

`build-gui\printflow_gui.exe --autoteste [--capturas <pasta>]` roda sem janela visível e usa as
**mesmas ações dos botões**. São 86 verificações (99 com as 13 capturas) em três partes:
* **Ponte (30):** dados reais nos pacotes, eventos sem perda nesse cenário, GUI sem travar durante um comando
  demorado, 40 comandos em ordem, troca de simulação com destruição da antiga, encerramento.
* **Robustez (18):** entradas inválidas no diálogo "Novo processo", nova simulação inválida sem derrubar a
  atual, troca de simulação e fechamento durante uma remoção graciosa, reenvio duplicado e contagem separada
  dos eventos perdidos no núcleo e descartados pela GUI.
* **Janela (38):** tabelas e números do Dashboard iguais ao núcleo, aviso no lugar dos gráficos enquanto
  não há trabalhos e gráficos de volta quando eles chegam, indicador "Executando...", falha/recuperação de
  worker, filtros de eventos, DLQ e reenvio, página Testes rodando o cenário 15, fechamento seguro.

Na página **Testes** da GUI dá para rodar estes mesmos 24 cenários e ver a saída ao vivo. Eles rodam em
outro processo (`printflow.exe`) e não interferem na simulação da janela.

## Validação da v3.0 (02/12/2026)

A v3.0 mudou só a aparência da GUI e o autoteste. O núcleo, a CLI e a ponte (Coletor, Executor e
PonteNucleo) não mudaram. O ambiente é o mesmo da validação anterior.

| Teste | Resultado |
|---|---|
| Compilação do zero com a GUI (`-Wall -Wextra -pedantic`) | sem warnings |
| CTest (24 cenários, catálogo e 14 testes da CLI) | 39/39 |
| Autoteste da GUI | 86/86 em 5 execuções |
| Autoteste com capturas | 99/99; as 13 capturas foram conferidas visualmente |
| `compilar_gui.bat` numa cópia do projeto | sem warnings; a pasta gerada passou no autoteste (86/86) com o MSYS2 fora do PATH |

Como o núcleo e a CLI não mudaram, estes testes **não foram repetidos** na v3.0: 100 repetições dos
cenários, UBSan, `compilar.bat`, códigos de saída da CLI e Prometheus. ASan e TSan continuam sem execução.
O uso da janela com mouse e teclado, incluindo os diálogos, não foi testado.

## Validação completa anterior (01/12/2026)

Windows 10, MSYS2 UCRT64, GCC 16.2.0, CMake 4.5.1, Ninja 1.13.2 e Qt 6.12.1:

| Teste | Resultado |
|---|---|
| Compilação do zero com a GUI (`-Wall -Wextra -pedantic`) | sem warnings |
| Cada cenário em um processo separado | 24/24 |
| `--testes`, duas execuções seguidas | 24/24 e 24/24 |
| CTest (24 cenários, catálogo e 14 testes da CLI) | 39/39 |
| 100 repetições de cada cenário 14, 17, 18, 19, 20 e 21 | 600/600 |
| Autoteste da GUI | 84/84 (92/92 com capturas) |
| UBSan em modo *trap* + `_GLIBCXX_ASSERTIONS` + `float-cast-overflow` | 24/24 em duas execuções |
| `compilar.bat` numa cópia do projeto (g++ do MSYS2, `-static`) | sem warnings, 24/24 |
| Códigos de saída e opções inválidas da CLI | 15/15 |
| Formato do Prometheus | as mesmas 57 linhas HELP/TYPE e as mesmas séries da versão anterior |
| ASan e TSan | **não executados** (o GCC do MSYS2 não tem as bibliotecas) |

**Os testes detectam os defeitos?** Em uma cópia do projeto, 31 defeitos foram colocados no código, um por
vez: inserir um trabalho depois do corte, liberar uma vaga a mais, devolver um trabalho para o fim da fila,
não esperar uma impressora que está saindo, confirmar página sem comunicação, esquecer a última exportação,
entre outros. Os cenários detectaram **30**. O que sobrou (não devolver a vaga de um envio recusado no
encerramento) só muda o valor interno do semáforo; ele foi detectado por um programa de teste separado,
fora do repositório, que lê esse valor diretamente e conferiu `vagas = capacidade − ocupação` em 3.000
rodadas de envios, conclusões, falhas, reenvios e encerramentos simultâneos. Isso mostra que os testes
detectam **esses** defeitos, não qualquer erro possível.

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
