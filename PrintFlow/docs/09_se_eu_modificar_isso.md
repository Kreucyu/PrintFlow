# 09 · "Se eu modificar isso, o que acontece?"

Para cada alteração: **o que muda**, **o que deixa de funcionar**, **que erro pode surgir**, **como
perceber** e **como corrigir**. Experimente de verdade: faça a mudança, compile, rode o cenário indicado
e depois desfaça.

---

### 1. Remover o mutex da fila (`mutexFila` no `Spooler`)

* **O que muda:** a inserção na fila (processos, `inserirNaFila`) e a retirada (escalonador, `fila.erase`) passam a rodar ao mesmo tempo.
* **O que deixa de funcionar:** a garantia de ids únicos (`proximoId++` não é atômico) e a integridade do
  `std::deque`.
* **Erro possível:** condição de corrida. Dois trabalhos com o mesmo id, trabalho "sumindo", contador de
  ocupação errado ou até travamento do programa por estrutura corrompida. É **intermitente**: às vezes
  funciona, o que torna o erro perigoso.
* **Como perceber:** cenário 2 (ids únicos) e cenário 13 (80 ids únicos e soma de páginas), rodados várias vezes.
* **Correção:** toda leitura e escrita de `fila`, `concluidos`, `dlq`, `proximoId` e contadores dentro de
  `std::lock_guard<std::mutex> trava(mutexFila)`.

### 2. Remover os semáforos

**2a. Sem `trabalhosProntos`** (o escalonador não faz mais o DOWN):
* **O que muda:** o escalonador não tem onde dormir quando a fila está vazia.
* **Erro possível:** para "esperar trabalho" seria preciso um laço `while (fila.empty()) {}`: **busy
  waiting** (100% de um núcleo de CPU). Sem o semáforo, `retirarProximoTrabalho` também poderia ser chamado
  com a fila vazia, e ele conta com o DOWN para nunca encontrar a fila vazia (comportamento indefinido).
* **Como perceber:** gerenciador de tarefas com CPU alta parada; ou o escalonador "girando" sem fazer nada.
* **Correção:** voltar o semáforo, ou usar uma variável de condição com o predicado `!fila.empty()`.

**2b. Sem `vagas`:**
* **O que muda:** acaba o limite de capacidade.
* **O que deixa de funcionar:** backpressure (cenário 11 falha: nada é rejeitado e a ocupação passa da capacidade).
* **Erro possível:** sob carga muito alta, a memória cresce sem limite.
* **Correção:** voltar o DOWN em `enviarTrabalho` e o UP em `concluirTrabalho`/DLQ.

### 3. Trocar FIFO por outro algoritmo

* **Como fazer:** no modo interativo, `--sjf` (os cenários de teste sempre usam FIFO); no código, troque o
  `return 0;` do ramo FIFO de `Escalonador::escolherTrabalho` por outra regra.
* **O que muda:** a ordem de despacho. Com SJF, trabalhos menores passam na frente (entre os que estão
  esperando ao mesmo tempo).
* **O que deixa de funcionar:** a regra da especificação. Se o ramo FIFO for alterado (por exemplo, para
  LIFO), os cenários 2, 9 e 15 falham, porque esperam a ordem de chegada e os números 25,0/35,8.
* **Efeito colateral:** **starvation**. Um trabalho grande pode nunca ser impresso se sempre chegarem
  menores.
* **Como perceber:** `relatorio` mostra trabalhos concluídos fora da ordem dos ids; o cenário 15 mostra a
  comparação (SJF: espera média 7,4 no cenário A).
* **Correção:** voltar a `return 0;` (frente da fila) para FIFO.

### 4. Impressora deixar de ser uma thread

* **O que muda:** "imprimir" teria de acontecer na thread de quem chama (por exemplo, o escalonador).
* **O que deixa de funcionar:** paralelismo entre impressoras (só uma imprimiria por vez, porque o
  escalonador ficaria preso até terminar) e o requisito da especificação ("cada impressora roda como uma thread").
* **Erro possível:** o tempo total vira a soma de todos os trabalhos; a remoção no meio da impressão não
  tem a quem interromper.
* **Como perceber:** cenário 3 (três impressoras deveriam trabalhar ao mesmo tempo); cenário 16/B
  (tempo total muito maior que 62).
* **Correção:** manter a thread em `Impressora::iniciar()`/`executar()`.

### 5. Remover a condição de espera da impressora

**5a. Tirar o predicado** de `cv.wait(trava, [this] { return trabalhoAtual.has_value() || estado == EstadoImpressora::ENCERRANDO; })`:
* **Erro possível:** despertar espúrio. A thread acorda sem trabalho e acessa `trabalhoAtual->...` vazio
  (comportamento indefinido, provável queda do programa). Ou o aviso perdido: o `notify` veio antes do
  `wait` e a impressora dorme para sempre com trabalho atribuído.
* **Como perceber:** travamentos raros nos cenários 3 e 13; trabalho "IMPRIMINDO" que nunca avança.

**5b. Trocar a espera por um laço que verifica `trabalhoAtual` sem dormir:** busy waiting, CPU alta.

* **Correção:** sempre `wait` com predicado (sincronização condicional).

### 6. Não devolver o trabalho interrompido à fila

* **Onde:** em `Impressora::entregarTrabalho`, trocar `spooler.devolverTrabalho(...)` por nada.
* **O que deixa de funcionar:** a regra principal da especificação ("sem perder nenhum job").
* **Erro possível:** o trabalho some, a vaga dele no spool **nunca** é liberada (a ocupação fica errada para
  sempre) e o processo que pediu nunca recebe a impressão.
* **Como perceber:** cenário 7 (fila vazia após a remoção), cenário 14 (aceitos ≠ fila + concluídos), métrica
  `printflow_spool_pending_jobs` maior que fila + em execução.
* **Correção:** sempre entregar o trabalho ao Spooler (`concluirTrabalho` ou `devolverTrabalho`). O trabalho
  precisa estar sempre em **um** lugar.

### 7. Remover o controle de páginas restantes

* **O que muda:** se o trabalho voltar sempre com `totalPaginas`, a impressão recomeça do zero a cada
  interrupção.
* **O que deixa de funcionar:** "o que já foi impresso não se perde" (especificação).
* **Erro possível:** páginas duplicadas e trabalho que nunca termina se houver falhas frequentes.
* **Como perceber:** cenário 7 (B imprimiria 10 páginas, não só as restantes; total ≠ 10), cenário 12
  (total ≠ 40).
* **Correção:** `paginasRestantes` só diminui na confirmação e viaja junto com o trabalho.

### 8. O Spooler deixar de controlar a fila

(Ex.: cada impressora com sua própria fila, ou processos entregando direto à impressora.)
* **O que deixa de funcionar:** FIFO **global**; balanceamento automático (uma fila pode ficar cheia
  enquanto outra impressora está ociosa); remover impressora fica difícil (para onde vão os trabalhos da
  fila dela?).
* **Erro possível:** trabalhos esperando atrás de uma impressora lenta enquanto uma rápida está livre;
  processos presos à impressora (sem spooling).
* **Como perceber:** cenário 3 (uma impressora sem trabalho) e cenário 4.
* **Correção:** fila única no Spooler; impressoras só recebem trabalho do Escalonador.

### 9. Remover o monitoramento

* **Teste sem mudar código:** `monitoramento off`.
* **O que muda:** nada na impressão. Os trabalhos continuam sendo concluídos.
* **O que deixa de funcionar:** eventos, contadores (recebidos, concluídos, interrupções...), log ao vivo e
  parte do painel. As médias de tempo continuam corretas, porque vêm da lista de concluídos do Spooler.
* **Como perceber:** `painel` mostra "[MONITORAMENTO DESLIGADO]" e contadores congelados enquanto `fila`
  e `relatorio` continuam mudando.
* **Lição:** observabilidade **observa**; ela não controla o sistema.

### 10. Um worker não enviar heartbeat

* **Como provocar:** `falhar-worker <id>`.
* **O que acontece:** as impressoras dele param de confirmar páginas; atraso > `limiteDegradado` →
  DEGRADED (sem trabalhos novos); atraso > `timeoutOffline` → OFFLINE (trabalhos devolvidos à fila com
  `falhas++`).
* **Se o VerificadorDeSaude não existisse:** os trabalhos ficariam presos no worker para sempre.
* **Se o timeout for muito curto:** lentidão momentânea vira falso OFFLINE e encheria a DLQ.
* **Como perceber:** `monitor` mostra o estado e a idade do heartbeat; eventos `WORKER_*`.

### 11. Aumentar a capacidade da fila

* **Como:** `--capacidade 1000`.
* **O que muda:** o backpressure quase nunca acontece; os processos nunca são freados.
* **Efeito:** mais trabalhos esperando = tempos de espera maiores (a fila cresce em vez de recusar).
  Mais memória usada.
* **Lição:** capacidade grande não acelera nada; ela só troca "recusar cedo" por "esperar muito". A vazão
  continua limitada pela soma das velocidades das impressoras.

### 12. Remover o limite de tentativas

* **Como:** `--limite-falhas 0` (sem limite).
* **O que muda:** a DLQ nunca recebe nada.
* **Erro possível:** um trabalho que sempre falha (ex.: impressora com defeito permanente) volta para a
  fila **para sempre**, ocupando vaga e a impressora: "trabalho envenenado" (*poison message*) em loop.
* **Como perceber:** `interrupcoes` do trabalho crescendo sem fim; cenário 12 falha (DLQ vazia).
* **Correção:** limite > 0 (padrão 3).

---

## Extras que costumam aparecer em perguntas

### 13. Fazer o `join` dentro da trava do registro
Em `removerImpressora`, fazer o join (`esperarSaida`) dentro do bloco com `lock_guard`.
* **Risco de deadlock:** se a impressora tiver acabado de terminar um trabalho e estiver chamando
  `avisarQueImpressoraFicouLivre`, ela precisa do `mutexRegistro`, que o gerenciador segura enquanto espera
  por ela. A janela é pequena, então é um bug **raro e difícil de reproduzir** (o pior tipo).
* **Efeito garantido:** numa remoção **graciosa**, o sistema inteiro para durante o trabalho atual. O
  escalonador e o verificador de saúde ficam esperando a trava do registro e nenhuma outra impressora recebe
  trabalho.
* **Regra:** nunca espere uma thread (join) segurando uma trava que ela possa precisar.

### 13b. Avisar o registro segurando o mutex da impressora
Em `Impressora::entregarTrabalho`, mover `avisarQueFicouLivre();` para antes de `trava.unlock();`.
É uma **inversão da ordem das travas**: a impressora segura o próprio mutex e pede o `mutexRegistro`, e o
escalonador segura o `mutexRegistro` e pede o mutex da impressora (em `estaDisponivel`). É uma espera
circular, e o deadlock aparece com facilidade no cenário 13. É o exercício 7 do doc 12.

### 14. Dar `notify` sem travar (em `avisarQueImpressoraFicouLivre`)
Funciona quase sempre. Raramente o escalonador perde o aviso e dorme com impressora livre e fila cheia,
até outro evento acordá-lo. É o "aviso perdido" (lost wakeup), um bug intermitente difícil de reproduzir.

### 15. Trocar `cv.wait_until` por `sleep_for` na impressora
A remoção e as falhas só são percebidas no fim da página: a "interrupção" deixa de ser imediata. O resto
funciona.

### 16. Inverter a ordem das travas em um lugar
Ex.: alguma função que trave `mutexFila` e depois `mutexRegistro`. Basta outra thread fazer o contrário
(o escalonador faz registro → fila) para existir **espera circular**: as 4 condições de deadlock ficam
presentes. Veja `exemplos/deadlock_didatico.cpp`.

### 17. Mudar a velocidade do relógio
`--ms-por-segundo 500` deixa tudo 5× mais lento, o que ajuda a ver cada passo na apresentação. Os tempos
**simulados** (espera, retorno) não mudam. Só muda quanto tempo real eles levam.
