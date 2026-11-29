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
| `std::atomic` | flags e contadores simples lidos fora de mutex | `encerrando`, `produtoresAguardandoVaga`, `ativo`, `paginasImpressas` |

Não usamos `std::binary_semaphore`: o papel de "semáforo binário para exclusão mútua" é feito pelo
`std::mutex`, que é exatamente isso ("Mutex: semáforo iniciado com 1 aplicado à exclusão mútua" no
material da disciplina) e funciona com `lock_guard` e com variáveis de condição.

## 2. Os dois semáforos (produtor-consumidor)

### Semáforo `vagas` — o "vazio" da disciplina

| Pergunta | Resposta |
|---|---|
| Onde está | `Spooler::vagas` (`std::counting_semaphore<>`) |
| Valor inicial | `capacidadeDoSpool` (padrão 50) |
| **DOWN / P** | `Spooler::enviarTrabalho`: `vagas.try_acquire()` e, se o spool estiver cheio, `vagas.try_acquire_for(espera)`; também `reenviarDaDLQ` |
| **UP / V** | `Spooler::concluirTrabalho` (trabalho saiu do spool) e o envio para a DLQ em `devolverTrabalho` |
| Quem bloqueia | a thread do **Processo**, quando o spool está cheio |
| Como é liberada | quando algum trabalho termina ou vai para a DLQ (UP), ou pelo tempo limite (rejeição controlada) |
| No encerramento | `Spooler::encerrar` faz `vagas.release(produtoresAguardandoVaga)`; quem acorda vê `encerrando`, devolve a vaga e sai |

Por que a vaga só volta na **conclusão** (e não quando o trabalho sai da fila)? Para que um trabalho
interrompido sempre tenha lugar para voltar sem esperar (ver doc 01, conflito 1).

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
| `Spooler::mutexFila` | `fila`, `concluidos`, `dlq`, `proximoId`, `ocupacao`, picos | **inserção** (`enviarTrabalho`), **remoção** (`retirarProximoTrabalho`), **mudança de estado** do trabalho ao concluir/devolver, DLQ, `foto` |
| `GerenciadorImpressoras::mutexRegistro` | lista de workers e impressoras, estado dos workers | adicionar/remover, falhas, heartbeat, a decisão do escalonador inteira |
| `Impressora::mutex` (um por impressora) | `estado`, `trabalhoAtual`, pedido de interrupção, métricas da impressora | **atualização do estado das impressoras**, cada página confirmada |
| `Monitoramento::mutex` | histórico de eventos e contadores | **atualização de métricas compartilhadas** |
| `Processo::mutex` | estado/contadores do processo, flag `cancelado` | espera entre envios |

**Regra: nunca fazer coisa demorada segurando trava.** A impressora **solta** o mutex enquanto espera
cada página (`wait_until` solta automaticamente) e solta de novo antes de chamar o Spooler. O `join` de
uma impressora removida é feito **sem** a trava do registro.

## 4. Variáveis de condição (o "monitor" da disciplina)

| Variável | Quem dorme nela | Condição (predicado) | Quem acorda (notify) |
|---|---|---|---|
| `GerenciadorImpressoras::cvImpressoraLivre` | Escalonador | "existe impressora DISPONIVEL em worker ONLINE" ou "parar" | impressora terminou, adicionada, reparada, worker ONLINE, encerramento |
| `Impressora::cv` | thread da impressora | "tenho trabalho" ou "devo encerrar"; durante a página: "pediram interrupção" | `atribuirTrabalho`, `solicitarEncerramento`, `registrarFalha` |
| `Spooler::cvConclusao` | testes (`aguardarConcluidos`) | "n trabalhos concluídos" | `concluirTrabalho`, DLQ, encerramento |
| `Processo::cv` | thread do processo (entre envios) | "fui cancelado" | `cancelar` |
| `VerificadorDeSaude::cv` | thread do verificador | "parar" | `encerrar` |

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
| `Spooler::encerrando` | lido por várias threads fora do mutex (antes/depois de semáforos) |
| `Spooler::produtoresAguardandoVaga` | o encerramento precisa saber quantos acordar; incremento simples |
| `Monitoramento::paginasImpressas` | só "somar 1" muitas vezes por segundo; mutex seria exagero |
| `Monitoramento::ativo` | liga/desliga lido por todas as threads |

## 6. Deadlock: como o PrintFlow evita

As 4 condições (todas precisam existir para haver deadlock): exclusão mútua, reter e esperar, não
preempção, espera circular. **Basta quebrar uma.** O PrintFlow quebra a **espera circular**:

```
Ordem obrigatória:  mutexRegistro  ->  (mutex de uma Impressora | mutexFila)  ->  Monitoramento  ->  saída do terminal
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
* **Espera com limite** onde faz sentido: o produtor em spool cheio usa `try_acquire_for`.

O deadlock **não** foi colocado no sistema para demonstração. Existe um exemplo **isolado** em
`exemplos/deadlock_didatico.cpp` (duas threads com ordem de travas oposta, detectado por tempo limite, e a
versão corrigida com a mesma ordem).

## 7. Ciclo de vida das threads

| Thread | Criada em | Termina quando | Quem faz join |
|---|---|---|---|
| Processo | `Processo::iniciar` | acabam os pedidos ou é cancelado | `PrintFlow::encerrar` (ou destrutor) |
| Escalonador | `PrintFlow::iniciar` | `aguardarTrabalhoPronto` devolve false ou não há livres por encerramento | `PrintFlow::encerrar` |
| Impressora | `GerenciadorImpressoras::adicionarImpressora` | `deveEncerrar` (remoção ou encerramento) | `removerImpressora`/`removerWorker` (fora da trava) ou `encerrarImpressoras` |
| VerificadorDeSaude | `PrintFlow::iniciar` | `parar` | `VerificadorDeSaude::encerrar` |

**Garantia contra acesso a objeto destruído:** um objeto `Impressora` só é destruído **depois** do `join`
da sua thread. Durante a remoção, ele sai da lista **antes** (com a trava), então o escalonador nunca mais
o vê. O escalonador só usa ponteiros de impressora **enquanto segura** o `mutexRegistro`.

## 8. Por que duas impressoras nunca imprimem o mesmo trabalho

1. O trabalho é **movido** para fora da fila dentro da região crítica (`retirarProximoTrabalho`): depois
   disso ele não está mais na fila.
2. Só existe **um** consumidor da fila (o escalonador), e ele entrega cada trabalho a **uma** impressora.
3. A impressora guarda o trabalho em `trabalhoAtual` (cópia única) até devolvê-lo ao Spooler.

O cenário 13 confirma: 80 trabalhos, 80 ids únicos concluídos, e as páginas confirmadas somam exatamente
o total pedido.
