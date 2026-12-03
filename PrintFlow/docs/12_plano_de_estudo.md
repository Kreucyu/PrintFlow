# 12 · Plano de estudo de 2 dias

**Regra de ouro:** não basta ler. Cada bloco termina **executando** algo e explicando em voz alta para os
outros dois integrantes.

Antes de tudo (30 min, todos juntos): compilar (`compilar.bat`), rodar `build\printflow.exe --testes` e
anotar se todos os 24 cenários passaram. Depois `build\printflow.exe`, `demo`, `monitor 20`.

---

## Dia 1 · Entender o funcionamento normal

Objetivo do dia: **todos conseguem explicar o caminho de um trabalho, do processo até a conclusão, sem
olhar o código.**

| Horário | Estudo | Arquivos / docs | Prática |
|---|---|---|---|
| 1h | Problema, especificação, arquitetura | docs 01, 02, 13; README | desenhar no papel o diagrama do doc 02 de memória |
| 1h | O trabalho e seus estados; relógio; fórmulas | `TrabalhoImpressao.hpp`, `Relogio.hpp`, `Relatorio.hpp`, doc 07 §2-3 | calcular **à mão** os cenários A e B da especificação e conferir com `cenario 15` |
| 1h30 | O Spooler: fila, semáforos, mutex | `Spooler.hpp/.cpp`, doc 05 §2-3 | cada um explica `enviarTrabalho` linha a linha: onde é P, onde é V, onde é a região crítica |
| 1h | O Escalonador | `Escalonador.hpp/.cpp`, doc 04 §1 | rodar `cenario 4` e explicar por que o pequeno termina antes sem quebrar FIFO |
| 1h30 | A Impressora (thread, espera condicional, página por página) | `Impressora.hpp/.cpp` | rodar `cenario 1` e `cenario 3`; explicar `cv.wait` × `cv.wait_until` |
| 1h | Processos e o produtor-consumidor completo | `Processo.*`, doc 05 §2, doc 04 §1 | rodar `cenario 2`; explicar por que os ids nunca se repetem |
| 30 min | Revisão | doc 11, perguntas 1-28 | um integrante pergunta, outro responde, o terceiro confere no código |

**Checklist do fim do Dia 1 (cada um precisa conseguir):**
- [ ] explicar o que é spooling e por que a fila é única;
- [ ] dizer os 2 semáforos, valor inicial, onde é P, onde é V e quem bloqueia;
- [ ] explicar por que existe o `mutexFila` e o que aconteceria sem ele;
- [ ] calcular a espera média do cenário A à mão (25,0);
- [ ] explicar a diferença entre "ordem de despacho" e "ordem de término".

---

## Dia 2 · Dominar falhas, cenários e modificações

Objetivo do dia: **todos conseguem explicar o comportamento em situações inesperadas e alterar o código
sem medo.**

| Horário | Estudo | Arquivos / docs | Prática |
|---|---|---|---|
| 1h30 | Gerenciamento dinâmico e ciclo de vida das threads | `GerenciadorImpressoras.*`, doc 05 §6-7 | `cenario 5`, `6`, `7`; explicar por que o `join` é fora da trava |
| 1h | Interrupções e recuperação | doc 04 §2, doc 06 | ao vivo: `imprimir tese.pdf 60`, `rm-impressora`, `fila`, `eventos` |
| 1h | Workers e heartbeat | `Worker.hpp`, `VerificadorDeSaude.*`, doc 06 §3 | `cenario 10`; ao vivo: `demo`, `falhar-worker 2`, `monitor` |
| 45 min | Backpressure e DLQ | doc 06 | `cenario 11`, `cenario 12` |
| 45 min | Monitoramento e métricas | `Monitoramento.*`, `Metricas.*`, doc 07 §4-6 | `metricas`, `prometheus`, `monitoramento off` |
| 1h30 | **Exercícios de modificação** (abaixo) | doc 09 | cada integrante faz os seus e mostra aos outros |
| 1h | Ensaio da apresentação | doc 10 | cronometrar; trocar papéis na rodada de perguntas |
| 30 min | Perguntas | doc 11, perguntas 29-43 | rodada relâmpago |

### Se forem apresentar com a interface gráfica (+1h30 no Dia 2)

| Tempo | Estudo | Prática |
|---|---|---|
| 45 min | Doc 14 §3 a §5 e `src/gui/PonteNucleo.cpp`, `Coletor.cpp`, `Executor.cpp` (~340 linhas com os headers: é o que importa) | explicar no quadro as 3 threads da GUI e por que a tela nunca trava um mutex do núcleo |
| 30 min | Percorrer as 8 páginas com `Demo` rodando | para cada página, dizer de qual campo da `FotoSistema` vem cada número |
| 15 min | Rodar `build-gui\printflow_gui.exe --autoteste` e ler o `autoteste_gui.txt` | explicar o teste "remoção graciosa não bloqueia a GUI" |

Não é preciso decorar páginas, componentes e tema: são desenho de tela. As perguntas prováveis estão no
doc 14 §12.

---

## Exercícios práticos

Faça cada um, **compile**, rode o que está indicado, observe e **desfaça** (ou use `git stash`).

### Integrante 1 — Fila e escalonamento

1. **Alterar a velocidade de uma impressora.** Em `interface/Demonstracao.hpp` (`montarDemonstracao`), troque
   `"Matricial-C", 1.0` por `0.5`. **Esperado:** no `demo`, a Matricial-C fica com a utilização alta e
   demora mais; `relatorio` mostra retornos maiores para o que ela imprimiu.
2. **Adicionar uma nova impressora pela linha de comando.** `add-impressora Turbo 8` durante um `carga 5 10`.
   **Esperado:** Turbo pega a maioria dos trabalhos (é a mais rápida livre) e o throughput sobe.
3. **Política experimental.** Primeiro rode `cenario 15`: no final ele mostra as mesmas entradas com SJF
   (espera média 7,4 em vez de 25,0). Depois, ao vivo: `build\printflow.exe --sjf`, envie
   `processo X J1:30 J2:2 J3:60 J4:4 J5:12` **antes** de cadastrar impressora (para os 5 estarem juntos na
   fila), então `add-impressora A 2`, espere e use `relatorio`. **Esperado:** ordem de conclusão J2, J4, J5,
   J1, J3. (As esperas absolutas incluem o tempo que você levou para digitar o segundo comando.)
   **Para pensar:** se a impressora já existisse, por que o J1 seria impresso primeiro mesmo com SJF?
   (Porque ele chega sozinho e encontra a impressora livre: o SJF só escolhe entre trabalhos que estão
   esperando **ao mesmo tempo**.)
4. **Quebrar o FIFO de propósito.** Em `Escalonador::escolherTrabalho`, troque `return 0;` por
   `return fila.size() - 1;` (LIFO). **Esperado:** cenários 2, 9, 15 e 24 falham. Explique por quê e desfaça.

### Integrante 2 — Sincronização

5. **Alterar o limite da fila.** Rode com `--capacidade 3 --espera-vaga 0` e faça `carga 2 10` sem
   impressoras. **Esperado:** só 3 aceitos; os outros `TRABALHO_REJEITADO`; `metricas` mostra os rejeitados.
6. **Remover o mutex da fila** (só para ver): em `Spooler::enviarTrabalho`, troque
   `std::unique_lock<std::mutex> trava(mutexFila);` por
   `std::mutex outra; std::unique_lock<std::mutex> trava(outra);` (uma trava que ninguém mais usa: é como não
   travar). Rode `--cenario 13` e `--cenario 17` algumas vezes. **Esperado:** pode passar algumas vezes e
   falhar em outras (ids repetidos, contagem errada ou até o programa cair). Esse é o comportamento típico de
   uma condição de corrida. Desfaça.
7. **Provocar um deadlock de verdade (ordem de travas invertida):** em `Impressora::entregarTrabalho`, mova a
   linha `avisarQueFicouLivre();` para **antes** de `trava.unlock();`. Agora a impressora segura o próprio
   mutex e pede o `mutexRegistro`, enquanto o escalonador segura o `mutexRegistro` e pede o mutex da
   impressora (em `estaDisponivel`). Rode `--cenario 13`. **Esperado:** é muito provável que o cenário pare
   de progredir; depois de 60 s, o prazo do cenário encerra o programa com "o cenário travou". Desenhe o
   ciclo de espera no papel, aponte as 4 condições de Coffman e desfaça.
8. **Ver o deadlock isolado:** rode `build\deadlock_didatico.exe` e explique as 4 condições de Coffman.

### Integrante 3 — Falhas e observabilidade

9. **Alterar o limite de tentativas.** Rode `--cenario 12` e depois, em `testes/Ferramentas.cpp`
   (`configuracaoDeTeste`), troque `config.limiteDeFalhas = 3;` por `5` e rode `--cenario 12` de novo. **Esperado:** o cenário falha, porque depois de 3 falhas o trabalho
   ainda está na fila e não na DLQ. Entenda e desfaça. Depois, no modo interativo, use `--limite-falhas 0`
   e veja que nada vai para a DLQ.
10. **Desativar o monitoramento.** No modo interativo: `demo`, `monitoramento off`, `monitor 10`,
    `relatorio`. **Esperado:** o relatório mostra trabalhos concluídos, mas o painel mostra contadores
    congelados e "[MONITORAMENTO DESLIGADO]". Explique por que isso prova que o monitoramento só observa.
11. **Simular falha de worker.** `demo`, `falhar-worker 2`, `monitor 6`, `eventos 15`, `recuperar-worker 2`,
    `monitor 4`. **Esperado:** ONLINE → DEGRADED → OFFLINE → RECOVERING → ONLINE e os trabalhos do worker
    devolvidos com `falhas = 1`.
12. **Heartbeat mais tolerante.** Rode com `--timeout 100` e repita o exercício 11. **Esperado:** o worker
    fica DEGRADED por muito mais tempo antes de OFFLINE; os trabalhos dele ficam "parados" (sem confirmar
    páginas) por mais tempo. Discuta a troca entre detecção rápida e falso alarme.

### Desafios para todos (opcionais, mas ótimos para a arguição)

13. **Nova métrica:** em `Metricas.cpp`, exporte `printflow_dlq_reenvios_total` usando `m.reenviados`.
    Rode `prometheus` e confira.
14. **Novo critério de desempate:** em `Escalonador::escolherImpressora`, em caso de empate de velocidade,
    escolha a de **maior** id. Rode o cenário 3 e veja a distribuição mudar (ele continua passando; o 24,
    que confere esse desempate, falha).
15. **Explique, sem rodar:** o que aconteceria se `Spooler::inserirNaFila` usasse `fila.push_back` em vez de
    procurar a posição pela ordem de chegada? (Resposta no doc 03, seção Spooler; o cenário 24 confere.)
