# 06 · Falhas e recuperação

## 1. Tipos de interrupção (`MotivoInterrupcao`)

| Motivo | Origem | Conta como falha (DLQ)? | Estado da impressora depois |
|---|---|---|---|
| `REMOCAO_DA_IMPRESSORA` | `rm-impressora` ou `rm-worker` | **não** (regra do checkpoint) | sai do sistema |
| `FALHA_DA_IMPRESSORA` | `falhar-impressora` (atolamento) | sim | `COM_FALHA` até `reparar-impressora` |
| `FALHA_DO_WORKER` | worker declarado OFFLINE pelo heartbeat | sim | `COM_FALHA` até o worker voltar a ONLINE |
| `ENCERRAMENTO` | `sair` | não | thread termina |

Em todos os casos o trabalho **volta para a fila com as páginas que faltam** (ou vai para a DLQ, se
passar do limite de falhas). Nenhum trabalho aceito some.

## 2. Regra de confirmação de páginas (checkpoint por página)

Em `Impressora::executar`:

```cpp
bool interrompida = cv.wait_until(trava, relogio.instanteReal(prazo), [this] {
    return pedidoDeInterrupcao != MotivoInterrupcao::NENHUM;
});
if (interrompida) break;               // página em andamento NÃO conta
prazo += duracaoDaPagina;
if (!comunicacaoOk) continue;          // worker sem comunicação: página NÃO conta
trabalhoAtual->paginasRestantes--;     // só aqui a página passa a existir
```

**Uma página só é confirmada quando o tempo dela termina sem interrupção e com comunicação.**

### "Exatamente uma vez"? Não, e isso é dito de propósito

* Se a interrupção chega no meio de uma página, essa página é impressa de novo depois. Numa impressora
  real, metade (ou tudo) dela poderia ter saído no papel: **duplicata física possível**.
* Se o worker cai, as páginas "impressas" durante o tempo de detecção não são confirmadas e serão
  refeitas. Numa máquina real, o papel pode ter saído e o sistema não ficou sabendo.

Garantia do PrintFlow: **pelo menos uma vez (at-least-once) por página. Nenhuma página é perdida, mas
uma página pode ser impressa fisicamente duas vezes.** O contador de páginas conta cada página uma
única vez (só as confirmadas). Os cenários 7, 10, 12 e 13 verificam que a soma das páginas confirmadas
é exatamente o total pedido.

## 3. Os 7 cenários de falha

### Cenário 1 — Impressora removida sem trabalho
`removerImpressora`: tira da lista, pede encerramento, a thread acorda do `cv.wait` (`deveEncerrar`) e
termina; join; objeto destruído. **Nenhum trabalho é afetado.** Teste: cenário 6.

### Cenário 2 — Impressora removida durante a impressão
Interrupção imediata: a página em andamento não conta; o trabalho volta à fila (posição pela ordem de
chegada, normalmente a **frente**), `interrupcoes++`, `falhas` não muda. Outra impressora continua só
as páginas que faltam. Teste: cenário 7.

### Cenário 3 — Todas as impressoras indisponíveis
Sem impressoras (ou todas COM_FALHA, ou todos os workers fora de ONLINE): o escalonador dorme em
`cvImpressoraLivre`. Os trabalhos ficam em `PRONTO` na fila. Quando uma impressora é adicionada ou
reparada, ou um worker volta a ONLINE, há `notify` e a fila volta a andar. Testes: cenários 8 e 9.

### Cenário 4 — Worker falha durante o processamento
1. `falhar-worker`: o worker para de mandar heartbeat **e** suas impressoras perdem a comunicação (não
   confirmam páginas). O sistema central ainda não sabe disso.
2. O `VerificadorDeSaude` vê o atraso crescer: **DEGRADED** (atraso > `limiteDegradado`: termina o que
   tem, não recebe novos) e depois **OFFLINE** (atraso > `timeoutOffline`).
3. OFFLINE → todas as impressoras do worker recebem `registrarFalha(FALHA_DO_WORKER)` → trabalhos voltam
   à fila com o **progresso confirmado** e `falhas++`.
4. `recuperar-worker` → heartbeats voltam → **RECOVERING** → após `heartbeatsParaRecuperar` seguidos →
   **ONLINE**; impressoras reparadas; o escalonador volta a usá-las.

A detecção **não** acontece por um único atraso: é preciso passar do timeout, e o estado DEGRADED mostra
o problema antes disso. Teste: cenário 10.

### Cenário 5 — Sobrecarga (backpressure)
Semáforo `vagas` com valor inicial = capacidade. Comportamento configurável com `--espera-vaga`:
* `0` → **rejeita na hora**;
* `> 0` → o produtor **espera** até esse tempo e, se não abrir vaga, é rejeitado.

Nos dois casos: evento `FILA_CHEIA`, evento `TRABALHO_REJEITADO`, métrica `printflow_jobs_rejected_total`
e o retorno "vazio" para o processo (que conta em `rejeitados`). **Nenhum trabalho some em silêncio.**
Teste: cenário 11 (as duas políticas).

### Cenário 6 — Falhas consecutivas (DLQ)
`devolverTrabalho` com motivo de falha incrementa `falhas`. Se `falhas >= limiteDeFalhas`:
* estado `FALHOU`, `motivoDaFalha` preenchido (ex.: "atingiu o limite de 3 falhas; última: falha da
  impressora na Instavel");
* vai para a lista `dlq` (estrutura simples em memória);
* libera a vaga do spool (UP em `vagas`);
* comandos: `dlq` (ver) e `reenviar <id>` (volta para a fila com `falhas = 0`, mantendo as páginas já
  confirmadas).

Teste: cenário 12.

### Cenário 7 — Remoção graciosa
`rm-impressora <id> graciosa`: a impressora fica `ENCERRANDO` (não recebe novos), **termina o trabalho
atual** e só então sai. Proteção: se o worker dela estiver sem comunicação, a remoção graciosa nunca
terminaria (nenhuma página seria confirmada), então ela vira imediata automaticamente.

## 4. Onde cada falha aparece na observabilidade

| Situação | Eventos | Métricas |
|---|---|---|
| interrupção | `TRABALHO_INTERROMPIDO`, `TRABALHO_DEVOLVIDO` | `printflow_job_interruptions_total`, `printflow_jobs_requeued_total` |
| falha de impressora | `IMPRESSORA_COM_FALHA`, `IMPRESSORA_REPARADA` | `printflow_failed_printers` |
| worker | `WORKER_FALHA_SIMULADA`, `WORKER_DEGRADADO`, `WORKER_OFFLINE`, `WORKER_RECUPERANDO`, `WORKER_RECUPERADO` | `printflow_worker_status`, `printflow_worker_failures_total`, `printflow_worker_recoveries_total`, `printflow_worker_heartbeat_age_seconds` |
| sobrecarga | `FILA_CHEIA`, `TRABALHO_REJEITADO` | `printflow_jobs_rejected_total`, `printflow_spool_pending_jobs` |
| DLQ | `TRABALHO_NA_DLQ`, `TRABALHO_REENVIADO` | `printflow_jobs_failed_total`, `printflow_dlq_size` |
