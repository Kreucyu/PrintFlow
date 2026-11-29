# 08 · Testes e cenários de demonstração

## Como executar

```sh
build/printflow --testes        # os 16 cenários; código de saída = número de cenários que falharam
build/printflow --cenario 7     # só um cenário
```
No modo interativo: `cenarios` (lista), `cenario 7`, `testes`.

Cada cenário:
* cria um **PrintFlow novo** (não interfere no sistema do modo interativo);
* usa relógio rápido (1 s simulado = 5 a 50 ms reais) e heartbeat curto;
* imprime os eventos ao vivo, explica cada passo (`▸`) e termina com verificações `✔`/`✘`;
* é **reproduzível**: mesmas entradas e sementes fixas no teste de estresse.

A suíte inteira leva poucas dezenas de segundos.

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

## Testes da interface gráfica

`build-gui\printflow_gui.exe --autoteste [--capturas <pasta>]` roda sem janela visível e usa as
**mesmas ações dos botões**. São 66 verificações (74 com as capturas) em duas partes:
* **Ponte (30):** dados reais nos pacotes, eventos sem perda, GUI sem travar durante um comando demorado,
  40 comandos em ordem, troca de simulação com destruição da antiga, encerramento.
* **Janela (36):** tabelas e cartões iguais ao núcleo, indicador "Executando...", falha/recuperação de
  worker, filtros de eventos, DLQ e reenvio, página Testes rodando o cenário 15, fechamento seguro.

Na página **Testes** da GUI dá para rodar estes mesmos 16 cenários e ver a saída ao vivo. Eles rodam em
outro processo (`printflow.exe`) e não interferem na simulação da janela.

## Se um cenário falhar

1. Leia a linha `✘`: ela diz o que era esperado e mostra o valor medido.
2. Rode só ele (`--cenario N`) e acompanhe os eventos impressos acima da verificação.
3. Cenários 1 e 16 medem **tempo**. Se o computador estiver muito ocupado (antivírus, compilação em
   paralelo), os atrasos do SO podem passar da tolerância. Rode de novo com a máquina livre. Se persistir,
   aumente `msReaisPorSegundoSimulado` em `configuracaoDeTeste(...)` desse cenário (relógio mais lento =
   erro relativo menor).
4. Os outros cenários verificam **contagens e estados**, não tempo. Uma falha neles indica um bug de lógica
   ou de sincronização: comece olhando o doc 05.
