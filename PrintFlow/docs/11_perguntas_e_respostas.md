# 11 · Perguntas que o professor pode fazer (com respostas)

As respostas citam o código real. Se perguntarem algo que não está aqui, a regra é: responda pelo que o
código **faz**, não pelo que "um sistema ideal faria".

---

## Spooling e arquitetura

**1. O que é spooling?**
É colocar um **buffer** (a fila do spool) entre quem produz trabalhos de um dispositivo lento e o próprio
dispositivo. O processo entrega o arquivo ao spool e continua rodando; o spool guarda os pedidos e os
entrega ao dispositivo quando ele puder. No PrintFlow, `Processo::executar` chama
`spooler.enviarTrabalho(...)` e segue em frente sem esperar a impressão.

**2. Por que existe uma fila única?**
Para garantir a ordem de chegada (FIFO) **global** e para que qualquer impressora livre possa atender
qualquer trabalho. Com uma fila por impressora, um trabalho poderia esperar atrás de uma impressora lenta
enquanto outra está livre, e a remoção de impressora exigiria redistribuir filas.

**3. Por que o processo não acessa a impressora diretamente?**
Porque a impressora não é compartilhável (um trabalho por vez) e é lenta: o processo ficaria bloqueado
esperando. Além disso, o processo não precisa saber quais impressoras existem. Elas entram e saem a
qualquer momento, e só o Escalonador as conhece (modelo cliente-servidor).

**4. Onde aparece o modelo cliente-servidor?**
Processos são clientes e só falam com o Spooler (servidor). O Spooler não sabe quem são as impressoras; o
Escalonador e o Gerenciador cuidam disso. Dá para trocar o servidor por dentro sem mudar o cliente.

**5. O PrintFlow é um sistema operacional? É um sistema distribuído?**
Nenhum dos dois. É um **simulador** que roda em um processo, com threads, e reproduz mecanismos de SO
(spooling, sincronização, escalonamento). Os workers são **simulados**: não há rede nem outras máquinas.

**6. Um trabalho de impressão é um processo?**
Não. É uma **analogia didática**: o `TrabalhoImpressao` guarda dados de controle (id, estado, tempos), como
o PCB, e passa por estados parecidos (PRONTO/IMPRIMINDO/CONCLUÍDO ≈ pronto/executando/terminado). Mas ele
não tem registradores, espaço de endereçamento nem é executado pela CPU.

## Threads e sincronização

**7. Qual a diferença entre processo e thread?**
Processo tem espaço de endereçamento próprio (memória protegida dos outros). Threads de um mesmo processo
**compartilham** a memória e cada uma tem seu próprio contexto (pilha, registradores). No PrintFlow, o que
chamamos de "Processo" é uma **thread** que representa um processo do usuário. Por isso todos acessam o
mesmo Spooler, e por isso precisamos de exclusão mútua.

**8. Por que utilizamos threads?**
Porque as atividades são independentes e acontecem ao mesmo tempo: vários processos produzindo, várias
impressoras imprimindo em paralelo, o escalonador despachando e o verificador de saúde monitorando. Sem
threads, uma impressora lenta pararia todo o resto.

**9. Quantas threads existem?**
1 principal (terminal), 1 Escalonador, 1 VerificadorDeSaude, 1 por impressora, 1 por processo (enquanto
ele tem pedidos) e, opcionalmente, 1 de exportação Prometheus.

**10. Qual é a região crítica do sistema?**
Principalmente a manipulação da fila no Spooler: inserir (`enviarTrabalho`), retirar
(`retirarProximoTrabalho`) e devolver/concluir (`devolverTrabalho`, `concluirTrabalho`), protegidas por
`mutexFila`. Também são regiões críticas o registro de impressoras e workers (`mutexRegistro`), o estado de
cada impressora (mutex próprio) e os contadores do Monitoramento.

**11. Por que precisamos de exclusão mútua?**
Porque `fila.push_back`, `fila.erase` e `proximoId++` não são operações atômicas. Duas threads fazendo
isso ao mesmo tempo podem corromper o `deque`, gerar ids repetidos ou "perder" um trabalho (condição de
corrida). As 3 regras da disciplina valem: um por vez na região crítica, ninguém fora dela bloqueia os
outros, sem espera infinita.

**12. O que é um semáforo?**
Uma variável inteira não negativa manipulada só por duas operações atômicas: **DOWN/P** (se for 0,
bloqueia; senão, decrementa) e **UP/V** (incrementa e acorda quem esperava). Em C++20:
`std::counting_semaphore` com `acquire()` (P) e `release()` (V).

**13. Quais semáforos o PrintFlow usa?**
* `vagas`: começa com a **capacidade**; P em `enviarTrabalho` (o processo reserva lugar); V quando o trabalho
  **conclui** ou vai para a DLQ. Bloqueia o **processo** quando o spool está cheio.
* `trabalhosProntos`: começa com **0**; V quando um trabalho entra (ou volta) para a fila; P em
  `aguardarTrabalhoPronto`. Bloqueia o **escalonador** quando a fila está vazia.

**14. Qual a diferença entre mutex e semáforo?**
O mutex serve para **exclusão mútua**: tem dono (quem trava destrava) e é equivalente a um semáforo binário
iniciado em 1. O semáforo contador serve para **contar recursos/eventos** (vagas livres, trabalhos prontos)
e o P e o V podem ser feitos por threads diferentes (o processo faz P em `vagas` e a impressora faz o V).

**15. O que é produtor-consumidor e onde aparece?**
Produtores colocam itens num buffer limitado; consumidores retiram. É preciso esperar quando o buffer está
cheio (produtor) ou vazio (consumidor). No PrintFlow: processos produzem, a fila é o buffer, o Escalonador
consome (e entrega às impressoras). `vagas` = "vazio", `trabalhosProntos` = "cheio", `mutexFila` = mutex.

**16. O que é variável de condição e por que usamos além de semáforos?**
É o Wait/Signal dos monitores: a thread dorme até que uma **condição** seja verdadeira. Usamos quando a
condição não é só uma contagem. Exemplos: "existe impressora livre num worker ONLINE?"
(`cvImpressoraLivre`) e "tenho trabalho ou pediram interrupção?" (`cv` da impressora). Sempre com
predicado, para lidar com despertares espúrios.

**17. O que é busy waiting e como vocês evitam?**
É esperar num laço que verifica a condição sem parar (`while (fila.vazia()) {}`), gastando CPU à toa.
Todas as esperas do PrintFlow dormem: semáforo, `cv.wait`, `cv.wait_for` ou `cv.wait_until`. (A única
verificação periódica está nos **testes**, que "olham" o sistema a cada 5 ms; o sistema em si nunca faz isso.)

**18. O que acontece se duas impressoras tentarem retirar o mesmo trabalho?**
Não acontece. Só o Escalonador retira da fila, dentro da região crítica, e o trabalho é **movido** para fora
(deixa de estar na fila). Depois ele é entregue a **uma** impressora. O trabalho está sempre em exatamente
um lugar: fila, uma impressora, concluídos ou DLQ. O cenário 13 confirma (80 ids únicos e páginas exatas).

**19. Como o sistema evita deadlock?**
Quebrando a **espera circular**: todas as threads pegam as travas na mesma ordem (registro → impressora ou
fila → monitoramento). Além disso: a impressora solta a própria trava antes de chamar o Spooler; o `join` de
threads é feito fora de qualquer trava; nenhuma espera é infinita sem um jeito de ser acordada (o
encerramento acorda todo mundo). O deadlock só foi demonstrado num exemplo isolado
(`exemplos/deadlock_didatico.cpp`).

**20. O que é o "aviso perdido" (lost wakeup)?**
Quando o `notify` acontece entre a thread verificar a condição e começar a dormir: ela dorme e ninguém
mais avisa. Evitamos travando o `mutexRegistro` antes do `notify` em `avisarQueImpressoraFicouLivre`, já
que o escalonador segura essa trava da verificação até dormir.

## Escalonamento e tempos

**21. O que é escalonamento FIFO?**
Primeiro a chegar, primeiro a ser atendido, sem preempção por política: o trabalho da frente é sempre o
próximo a ser **despachado** (`Escalonador::escolherTrabalho` devolve 0).

**22. Como "a mais rápida livre" convive com FIFO?**
São escolhas de coisas diferentes: FIFO escolhe **qual trabalho** (o da frente); a regra da velocidade
escolhe **qual impressora** (entre as livres). Um trabalho posterior nunca é despachado antes de um
anterior. Ele pode **terminar** antes, se pegar uma impressora mais rápida ou for menor (cenário 4).

**23. Por que não SJF como algoritmo principal?**
A especificação pede FIFO. Além disso, SJF pode causar **starvation**: um trabalho grande espera para sempre se
sempre chegarem trabalhos pequenos. No spool o tamanho é conhecido (páginas), então o SJF é possível e
reduz a espera média (7,4 s contra 25,0 s no cenário A). Por isso ele existe como modo experimental
(`--sjf`) só para comparação.

**24. Com duas impressoras, por que o tempo total aumentou (54 → 62)?**
Porque J3 (60 páginas) foi despachado em t=2 para a única impressora livre, a lenta (B, 1 pág/s): 60 s. A
regra é gulosa: não espera a impressora rápida. A espera **média** caiu muito (25,0 → 6,8), mas o
último trabalho terminou mais tarde.

**25. O que é tempo de espera?**
Tempo em que o trabalho ficou **PRONTO na fila**. Sem interrupção: início − chegada. Com interrupção,
somamos todos os períodos na fila (`esperaAcumulada`).

**26. O que é tempo de retorno?**
Turnaround: da chegada ao spool até a conclusão (`fim − chegada`). Inclui espera, impressão e qualquer
tempo perdido em interrupções.

**27. O que é throughput?**
Vazão: trabalhos concluídos por unidade de tempo. No painel: trabalhos concluídos por minuto simulado.

**28. Como os tempos são medidos? Por que com threads não dá exatamente 25,0?**
Pelo `Relogio` (tempo simulado = tempo real ÷ fator de aceleração). O SO acorda cada thread alguns
milissegundos depois do prazo, e isso vira uma pequena diferença. A simulação determinística (cenário 15),
que usa as mesmas regras, dá os números exatos. O cenário 16 mostra a diferença real, que é pequena.

## Falhas e recuperação

**29. Onde estão as interrupções no PrintFlow?**
Remover uma impressora ocupada, simular falha de impressora ou o worker ficar OFFLINE fazem outra thread
"sinalizar" a impressora (`pedidoDeInterrupcao` + `notify`). A thread da impressora está dormindo no meio
da página (`wait_until`), acorda **antes do prazo**, para o que estava fazendo e devolve o trabalho.
IMPRIMINDO → PRONTO é a transição que a especificação chama de interrupção.

**30. O que acontece quando uma impressora falha?**
`falharImpressora` → `registrarFalha(FALHA_DA_IMPRESSORA)`: a impressora fica COM_FALHA, o trabalho é
interrompido e volta para a fila com as páginas que faltam e `falhas++`. Ela só volta a receber trabalho
depois de `reparar-impressora`.

**31. Como o trabalho é recuperado?**
`Spooler::devolverTrabalho`: estado volta a PRONTO, começa um novo período de espera, e ele é inserido
**na posição da sua ordem de chegada** (normalmente a frente da fila). Faz UP em `trabalhosProntos`, e o
escalonador entrega as páginas restantes à próxima impressora livre.

**32. Por que a remoção de impressora não conta como falha?**
Porque é uma ação administrativa prevista na especificação ("o job volta à fila com as páginas que faltam").
Se contasse, remover impressoras poderia mandar trabalhos para a DLQ, contrariando a regra da especificação.

**33. O que é uma Dead Letter Queue?**
Uma área separada para mensagens (aqui, trabalhos) que falharam vezes demais. Evita que um trabalho
"envenenado" fique em loop ocupando recursos. No PrintFlow é uma lista em memória (`Spooler::dlq`), com o
motivo da falha, visível pelo comando `dlq` e com reenvio manual (`reenviar <id>`).

**34. O que significa backpressure?**
O sistema "empurra de volta" quando está sobrecarregado: em vez de aceitar trabalho sem limite, freia o
produtor. No PrintFlow: semáforo `vagas`. Com o spool cheio, o processo espera (até um limite) ou é rejeitado
na hora, conforme a configuração, sempre com evento e métrica.

**35. Por que a vaga do spool só é liberada quando o trabalho conclui?**
Para que um trabalho interrompido sempre tenha lugar para voltar. Se a vaga fosse liberada ao sair da fila,
a volta poderia encontrar o spool cheio: ou o trabalho se perderia, ou a thread que remove a impressora
ficaria esperando vaga, com risco de deadlock.

**36. O sistema garante processamento exatamente uma vez?**
Não, e dizemos isso de propósito. Garantimos **pelo menos uma vez por página**: nenhuma página se perde,
porque o progresso confirmado é preservado. Mas a página que estava no meio quando houve a interrupção é
refeita, e numa impressora real ela poderia ter saído no papel. O mesmo vale para páginas "impressas"
enquanto o worker estava caído e não confirmou.

## Workers e observabilidade

**37. O que é um Worker Node?**
Um nó de processamento **simulado** que hospeda impressoras e tem um estado de saúde (ONLINE, DEGRADED,
OFFLINE, RECOVERING). Só workers ONLINE recebem trabalhos novos. Representa, de forma didática, máquinas de
um cluster.

**38. Como funciona o heartbeat?**
A thread `VerificadorDeSaude` acorda a cada `intervaloHeartbeat`. Workers sem falha "respondem" (o
`ultimoHeartbeat` vira agora). Ela calcula o atraso desde o último heartbeat: acima de `limiteDegradado` →
DEGRADED; acima de `timeoutOffline` → OFFLINE (trabalhos devolvidos); voltou a responder → RECOVERING; N
heartbeats seguidos → ONLINE.

**39. Por que não declarar o worker OFFLINE no primeiro atraso?**
Porque um atraso isolado pode ser lentidão momentânea. Declarar OFFLINE cedo demais interromperia trabalhos
à toa (falso positivo) e poderia mandar trabalhos para a DLQ. O timeout e o estado intermediário DEGRADED
equilibram rapidez de detecção e falsos alarmes.

**40. O que acontece se todos os workers falharem?**
Todos vão para OFFLINE, os trabalhos em andamento voltam para a fila (com `falhas++`) e o escalonador dorme
esperando uma impressora livre. Nenhum trabalho se perde. Quando um worker volta a ONLINE ou alguém adiciona
uma impressora, a fila volta a andar.

**41. O que significa observabilidade?**
Conseguir entender o que está acontecendo **por dentro** a partir do que o sistema mostra por fora: logs
(eventos), métricas e painel. No PrintFlow o `Monitoramento` só **observa**: dá para desligar
(`monitoramento off`) e a impressão continua igual.

**42. Qual a diferença entre métrica e log?**
O log registra **eventos individuais** com contexto ("J3 concluído na Laser-A às 14:03:22, espera 6,8 s"),
o que serve para investigar um caso. A métrica é um **número agregado** ("42 concluídos", "fila = 5"), que
serve para ver tendências, comparar e alertar. No PrintFlow os contadores são **derivados** dos eventos.

**43. Como o sistema encerra sem deixar threads presas?**
`PrintFlow::encerrar` segue uma ordem: cancela os processos e faz o corte no Spooler (quem espera vaga
percebe o corte em até 50 ms e desiste, sem nenhum UP extra em `vagas`; por isso não sobra permissão) →
acorda o escalonador (um UP em `trabalhosProntos`) → para o verificador → interrompe as impressoras,
inclusive as que estavam sendo removidas (trabalhos voltam para a fila), e faz join em todas → faz join do
escalonador. O cenário 14 testa threads bloqueadas de 6 formas diferentes, e os cenários 17 a 19 repetem os
momentos mais delicados e conferem que nada se perde e nada entra depois do corte.
