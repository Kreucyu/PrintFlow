# 05 · Concorrência e sincronização

> Resumo em uma linha: **semáforos contam** (quantas vagas, quantos trabalhos prontos), **mutexes
> protegem** (a fila e os estados) e **variáveis de condição fazem esperar por uma condição** (existe
> impressora livre? chegou trabalho para esta impressora?).

## 1. Ferramentas do C++20 usadas (e onde)

| Ferramenta | Para quê | Onde |
|---|---|---|
| `std::thread` | processos, impressoras, escalonador, verificador | `Processo`, `Impressora`, `Escalonador`, `VerificadorDeSaude` |
| `std::counting_semaphore` | contar vagas e trabalhos prontos | `Spooler::vagas`, `Spooler::trabalhosProntos` |
| `std::mutex` + `std::lock_guard` | exclusão mútua em regiões críticas curtas | todas as classes com estado compartilhado |
| `std::unique_lock` | trava que pode ser solta e retomada (exigida por `condition_variable`) | esperas em `cv` |
| `std::condition_variable` | sincronização condicional (Wait/Signal dos monitores) | impressora, registro, processo, verificador |
| `std::atomic` | flags e contadores simples lidos fora de mutex | `encerrando`, `ativo`, `paginasImpressas` |

Não usamos `std::binary_semaphore`: o papel de "semáforo binário para exclusão mútua" é feito pelo
`std::mutex`, que é exatamente isso ("Mutex: semáforo iniciado com 1 aplicado à exclusão mútua" no
material da disciplina) e funciona com `lock_guard` e com variáveis de condição.

## 2. Os dois semáforos (produtor-consumidor)

### Semáforo `vagas` — o "vazio" da disciplina

| Pergunta | Resposta |
|---|---|
| Onde está | `Spooler::vagas` (`std::counting_semaphore<>`) |
| Valor inicial | `capacidadeDoSpool` (padrão 50) |
| **DOWN / P** | `Spooler::enviarTrabalho`: `vagas.try_acquire()` e, se o spool estiver cheio, `esperarVaga()`; também `reenviarDaDLQ` |
| **UP / V** | `Spooler::concluirTrabalho` (trabalho saiu do spool), a ida para a DLQ e a devolução de uma vaga que não foi usada (envio ou reenvio recusado) |
| Quem bloqueia | a thread do **Processo**, quando o spool está cheio |
| Como é liberada | quando algum trabalho termina ou vai para a DLQ (UP), pelo tempo limite (rejeição controlada) ou pelo encerramento |
| No encerramento | `Spooler::encerrar` **não** mexe em `vagas`. Quem está esperando percebe o encerramento em até 50 ms e desiste (ver abaixo) |

Por que a vaga só volta na **conclusão** (e não quando o trabalho sai da fila)? Para que um trabalho
interrompido sempre tenha lugar para voltar sem esperar (ver doc 01, conflito 1).

#### Como acordar os produtores sem sobrar permissão no semáforo

O **corte** é o instante em que `encerrando` vira `true`, com `mutexFila` travado. A inserção verifica
`encerrando` com essa **mesma trava**, no envio e no reenvio da DLQ: um trabalho entra antes do corte ou
não entra. Quem pegou uma vaga e encontra o corte não insere e **devolve** a vaga.

Quem está esperando vaga não é acordado com um UP extra, porque essa permissão sobraria no semáforo. Em vez
disso, `esperarVaga()` espera em **fatias de 50 ms** e olha `encerrando` entre uma e outra:

```
enquanto não está encerrando e não passou do limite de espera:
    tenta pegar uma vaga por até 50 ms (try_acquire_until)
    se conseguiu, volta com a vaga
desiste
```

Como `encerrar()` não cria permissões, a conta fica simples. Cada permissão de `vagas` está em um de três
lugares: no semáforo (L), com um trabalho dentro do spool (O) ou, por um instante, com uma chamada em
andamento (H: pegou a vaga e ainda vai inserir ou devolver, ou tirou um trabalho e ainda vai fazer o UP).
Então, a qualquer momento:

```
L + O + H = capacidade
```

Quando tudo termina, H = 0. Resultado: **L = capacidade − ocupação**, sem sobrar nem faltar permissão.

O custo dessa simplicidade: um produtor bloqueado leva até 50 ms (tempo real) para perceber o encerramento.
O cenário 17 encerra com 5 produtores bloqueados e confere que todos desistem, que o motivo informado é o
encerramento e que nada entra depois do corte. O cenário 21 enche o spool até recusar para medir quantas
vagas sobraram de verdade.

### Semáforo `trabalhosProntos` — o "cheio" da disciplina

| Pergunta | Resposta |
|---|---|
| Onde está | `Spooler::trabalhosProntos` |
| Valor inicial | `0` (fila vazia) |
| **UP / V** | `enviarTrabalho` (novo trabalho), `devolverTrabalho` (voltou para a fila), `reenviarDaDLQ` |
| **DOWN / P** | `Spooler::aguardarTrabalhoPronto` → `trabalhosProntos.acquire()` |
| Quem bloqueia | a thread do **Escalonador**, quando a fila está vazia |
| Como é liberada | quando qualquer um dos UP acima acontece |
| No encerramento | `Spooler::encerrar` faz um UP extra; o escalonador acorda, vê `encerrando` e termina |

**Invariante (dá para explicar no quadro):** valor de `trabalhosProntos` + (1 se o escalonador já fez DOWN
e está esperando impressora) = tamanho da fila. Por isso, quando o escalonador chega a
`retirarProximoTrabalho`, a fila **nunca** está vazia.

### Sequência clássica (compare com o material, cap. 2)

```
Produtor (Processo)                     Consumidor (Escalonador)
  DOWN(vagas)                              DOWN(trabalhosProntos)
  lock(mutexFila)                          lock(mutexFila)
    insere na fila                           retira da fila
  unlock(mutexFila)                        unlock(mutexFila)
  UP(trabalhosProntos)                     ... entrega à impressora ...
                                           (UP(vagas) acontece quando o trabalho CONCLUI)
```

## 3. Mutexes e regiões críticas

| Mutex | Protege | Regiões críticas |
|---|---|---|
| `Spooler::mutexFila` | `fila`, `concluidos`, `dlq`, `proximoId`, `ocupacao`, picos e o **corte** do encerramento | **inserção** (`enviarTrabalho`), **remoção** (`retirarProximoTrabalho`), **mudança de estado** do trabalho ao concluir/devolver, DLQ, `encerrar`, `foto` |
| `GerenciadorImpressoras::mutexRegistro` | lista de workers e impressoras, estado dos workers, impressoras saindo | adicionar/remover, falhas, heartbeat, a decisão do escalonador inteira |
| `Impressora::mutex` (um por impressora) | `estado`, `trabalhoAtual`, pedido de interrupção, métricas da impressora | **atualização do estado das impressoras**, cada página confirmada |
| `Impressora::mutexDoJoin` | o `join` da thread da impressora | `aguardarTermino` (remoção e encerramento podem chamar ao mesmo tempo) |
| `Monitoramento::mutex` | histórico de eventos e contadores | **atualização de métricas compartilhadas** |
| `Processo::mutex` | flag `cancelado` | espera entre envios |
| `PrintFlow::mutexProcessos` | a lista de processos | `criarProcesso`, `foto` e o começo do encerramento |
| `PrintFlow::mutexCicloDeVida` | `iniciado` e `encerrado` | `iniciar` e `encerrar` inteiros. Nenhuma thread interna usa essa trava, então segurá-la durante os joins não causa deadlock |
| `PrintFlow::mutexArquivo` | a gravação do arquivo do Prometheus | `exportarPrometheus` |

**Regra: nunca fazer coisa demorada segurando trava.** A impressora **solta** o mutex enquanto espera
cada página (`wait_until` solta automaticamente) e solta de novo antes de chamar o Spooler. O `join` de
uma impressora removida é feito **sem** a trava do registro.

## 4. Variáveis de condição (o "monitor" da disciplina)

| Variável | Quem dorme nela | Condição (predicado) | Quem acorda (notify) |
|---|---|---|---|
| `GerenciadorImpressoras::cvImpressoraLivre` | Escalonador | "existe impressora DISPONIVEL em worker ONLINE" ou "encerrando" | impressora terminou, adicionada, reparada, worker ONLINE, encerramento |
| `Impressora::cv` | thread da impressora | "tenho trabalho" ou "estado ENCERRANDO"; durante a página: "pediram interrupção" | `atribuirTrabalho`, `interromper` (encerramento, falha, perda de comunicação) |
| `Processo::cv` | thread do processo (entre envios) | "fui cancelado" | `cancelar` |
| `VerificadorDeSaude::cv` | thread do verificador | "parar" | `encerrar` |
| `PrintFlow::cvExportacao` | thread da exportação | "parar" | `encerrarExportacao` |

Sempre usamos `wait` **com predicado**: a condição é verificada de novo ao acordar, então um despertar
espúrio não causa erro.

### O "aviso perdido" (lost wakeup) e por que travamos para notificar

`GerenciadorImpressoras::avisarQueImpressoraFicouLivre` trava o `mutexRegistro` só para dar `notify`. Sem
isso, poderia acontecer:

1. o escalonador verifica "há impressora livre?" → não;
2. **antes** de ele começar a dormir, a impressora fica livre e dá `notify` (ninguém está dormindo ainda);
3. o escalonador dorme, e ninguém vai acordá-lo.

Como o escalonador segura o `mutexRegistro` desde a verificação até dormir (`wait` solta a trava de forma
atômica), travar antes do `notify` garante que o aviso chega **depois** que ele já está dormindo.

## 5. Atômicos (só onde faz sentido)

| Atômico | Por quê |
|---|---|
| `Spooler::encerrando` | lido por várias threads fora do mutex; só **muda** com `mutexFila` travado (o corte) |
| `Monitoramento::paginasImpressas` | só "somar 1" muitas vezes por segundo; mutex seria exagero |
| `Monitoramento::ativo` | liga/desliga lido por todas as threads |
| `Processo::estado`, `enviados`, `rejeitados` | só a thread do processo escreve; a interface lê a qualquer momento |

## 6. Deadlock: como o PrintFlow evita

As 4 condições (todas precisam existir para haver deadlock): exclusão mútua, reter e esperar, não
preempção, espera circular. **Basta quebrar uma.** O PrintFlow quebra a **espera circular**:

```
Ordem obrigatória:  mutexCicloDeVida -> mutexArquivo -> mutexProcessos -> mutexRegistro
                    -> (mutex de uma Impressora | mutexFila) -> Monitoramento -> saída do terminal
```

Onde essa ordem aparece:
* **Escalonador:** segura `mutexRegistro` → chama `spooler.retirarProximoTrabalho` (`mutexFila`) → depois
  `impressora->atribuirTrabalho` (mutex da impressora). Fila e impressora **nunca** ficam travadas ao mesmo tempo.
* **Impressora:** segura só o próprio mutex; **solta** antes de chamar o Spooler e antes de avisar o registro.
* **Spooler:** nunca chama o registro nem impressoras; chama o Monitoramento **depois** de soltar `mutexFila`.
* **Monitoramento:** "folha": não chama ninguém (exceto o ouvinte, que só escreve no terminal).

Outras práticas:
* **Sem locks aninhados desnecessários**: a maioria dos métodos segura uma trava só.
* **Sem busy waiting**: toda espera é semáforo ou variável de condição.
* **join fora de trava**: nunca esperamos uma thread enquanto seguramos uma trava que ela possa precisar.
* **Espera com limite** onde faz sentido: o produtor em spool cheio usa `try_acquire_until`, em fatias de 50 ms.

O deadlock **não** foi colocado no sistema para demonstração. Existe um exemplo **isolado** em
`exemplos/deadlock_didatico.cpp` (duas threads com ordem de travas oposta, detectado por tempo limite, e a
versão corrigida com a mesma ordem).

## 7. Ciclo de vida das threads

| Thread | Criada em | Termina quando | Quem faz join |
|---|---|---|---|
| Processo | `Processo::iniciar` | acabam os pedidos ou é cancelado | `PrintFlow::encerrar` (ou destrutor) |
| Escalonador | `PrintFlow::iniciar` | `aguardarTrabalhoPronto` devolve false ou a lista de livres volta vazia (encerramento) | `PrintFlow::encerrar` |
| Impressora | `GerenciadorImpressoras::adicionarImpressora` | estado ENCERRANDO (remoção ou encerramento) | quem pediu a remoção (fora da trava) e/ou `GerenciadorImpressoras::encerrar` |
| VerificadorDeSaude | `PrintFlow::iniciar` | `parar` | `VerificadorDeSaude::encerrar` |
| Exportação (opcional) | `PrintFlow::iniciar` | `pararExportacao` (faz uma última exportação antes de sair) | `PrintFlow::encerrar` |

**Garantia contra acesso a objeto destruído:** cada `Impressora` é guardada num `shared_ptr`. Quem remove
fica com uma cópia até o `join` terminar, e o destrutor da impressora também faz o `join`. Durante a
remoção, ela sai da lista do worker **antes** (com a trava), então o escalonador nunca mais a vê. O
escalonador só usa ponteiros de impressora **enquanto segura** o `mutexRegistro`.

**Remoção x encerramento:** uma impressora em remoção já saiu do worker, mas a thread dela ainda está viva.
Ela fica na lista `saindo` até o `join` terminar. `GerenciadorImpressoras::encerrar()` pede ENCERRAMENTO
também a essas impressoras (o que interrompe uma remoção graciosa) e faz `join` de todas. Então, quando o
encerramento termina, nenhuma thread de impressora está viva. Quem pediu a remoção pode estar fazendo
`join` ao mesmo tempo: o `mutexDoJoin` deixa um de cada vez, e o segundo encontra a thread já terminada.
O evento IMPRESSORA_REMOVIDA é registrado por quem pediu a remoção, quando a chamada dele retorna; por isso
ele pode aparecer depois do "encerrado". Teste: cenário 19.

## 8. Por que duas impressoras nunca imprimem o mesmo trabalho

1. O trabalho é **movido** para fora da fila dentro da região crítica (`retirarProximoTrabalho`): depois
   disso ele não está mais na fila.
2. Só existe **um** consumidor da fila (o escalonador), e ele entrega cada trabalho a **uma** impressora.
3. A impressora guarda o trabalho em `trabalhoAtual` (cópia única) até devolvê-lo ao Spooler.

O cenário 13 confirma: 80 trabalhos, 80 ids únicos concluídos, e as páginas confirmadas somam exatamente
o total pedido.
