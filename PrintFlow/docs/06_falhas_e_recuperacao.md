# 06 · Falhas e recuperação

## 1. Tipos de interrupção (`MotivoInterrupcao`)

| Motivo | Origem | Conta como falha (DLQ)? | Estado da impressora depois |
|---|---|---|---|
| `REMOCAO_DA_IMPRESSORA` | `rm-impressora` ou `rm-worker` | **não** (regra da especificação) | sai do sistema |
| `FALHA_DA_IMPRESSORA` | `falhar-impressora` (atolamento) | sim | `COM_FALHA` até `reparar-impressora` |
| `FALHA_DO_WORKER` | worker declarado OFFLINE pelo heartbeat | sim | `COM_FALHA` até o worker voltar a ONLINE |
| `ENCERRAMENTO` | `sair` | não | thread termina |

Em todos os casos o trabalho **volta para a fila com as páginas que faltam** (ou vai para a DLQ, se
passar do limite de falhas). Nenhum trabalho aceito some.

**O primeiro motivo vale.** Se a impressora falha e é removida antes de a thread dela reagir, a interrupção
continua sendo uma falha e conta para a DLQ. A remoção ou o encerramento não a apaga (cenário 20).

## 2. Regra de confirmação de páginas (progresso salvo por página)

Em `Impressora::imprimirPaginas`:

```cpp
while (trabalhoAtual->paginasRestantes > 0) {
    const bool interrompida = cv.wait_until(trava, relogio.instanteReal(prazo), [this] {
        return pedidoDeInterrupcao != MotivoInterrupcao::NENHUM;
    });
    if (interrompida) return;

    prazo += duracaoDaPagina;
    if (comunicacaoOk) {
        trabalhoAtual->paginasRestantes--;
        paginasImpressas++;
        monitor.contarPaginaImpressa();
    }
}
```

* `if (interrompida) return;`: a página em andamento **não** conta.
* `if (comunicacaoOk)`: com o worker sem comunicação, a página **não** conta.
* `paginasRestantes--`: só aqui a página passa a existir.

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
`removerImpressora`: tira do worker, pede encerramento, a thread acorda do `cv.wait` (estado ENCERRANDO) e
termina; join. **Nenhum trabalho é afetado.** Teste: cenário 6.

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

Para sair de OFFLINE, o atraso precisa estar dentro dos **dois** limites. Se `timeoutOffline` for menor que
`limiteDegradado` (a CLI permite; a GUI não), o worker pula o estado DEGRADED, mas não se "recupera" sem
mandar heartbeat (cenário 20).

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
atual** e só então sai. Ela é interrompida em dois casos, e o trabalho volta à fila com o progresso, sem
contar falha:
* **o worker dela está ou fica sem comunicação:** nenhuma página seria confirmada e a remoção nunca
  terminaria, então ela vira imediata;
* **o sistema é encerrado:** o encerramento não espera um trabalho longo. Na CLI e na GUI isso não acontece,
  porque os comandos rodam em ordem e a remoção termina antes. Só afeta quem usa a API com várias threads.

O evento `IMPRESSORA_REMOVIDA` diz se a remoção foi graciosa ou imediata. Se uma remoção graciosa foi
interrompida, o motivo aparece no evento `TRABALHO_INTERROMPIDO`, registrado pela própria impressora logo
antes. Teste: cenário 19.

**Uma página confirmada pode voltar para a fila?** Não. Confirmar uma página e pedir uma interrupção usam a
mesma trava (`Impressora::mutex`). Se o pedido chega antes, a página não conta. Se a confirmação chega
antes, `paginasRestantes` já diminuiu. Depois da última página, o trabalho sai da impressora sem soltar a
trava, e o pedido não encontra mais nada para interromper.

## 4. Onde cada falha aparece na observabilidade

| Situação | Eventos | Métricas |
|---|---|---|
| interrupção | `TRABALHO_INTERROMPIDO`, `TRABALHO_DEVOLVIDO` | `printflow_job_interruptions_total`, `printflow_jobs_requeued_total` |
| falha de impressora | `IMPRESSORA_COM_FALHA`, `IMPRESSORA_REPARADA` | `printflow_failed_printers` |
| worker | `WORKER_FALHA_SIMULADA`, `WORKER_DEGRADADO`, `WORKER_OFFLINE`, `WORKER_RECUPERANDO`, `WORKER_RECUPERADO` | `printflow_worker_status`, `printflow_worker_failures_total`, `printflow_worker_recoveries_total`, `printflow_worker_heartbeat_age_seconds` |
| sobrecarga | `FILA_CHEIA`, `TRABALHO_REJEITADO` | `printflow_jobs_rejected_total`, `printflow_spool_pending_jobs` |
| DLQ | `TRABALHO_NA_DLQ`, `TRABALHO_REENVIADO` | `printflow_jobs_failed_total`, `printflow_dlq_size` |
| exportação Prometheus | `SISTEMA` (origem "Prometheus"): o início de cada sequência de falhas | — |

## 5. Validação das entradas

As regras ficam em `nucleo/Validacao.hpp` e valem para a CLI, a GUI e o núcleo. Um erro mostra o campo, o
valor recebido e a faixa aceita. Números digitados precisam estar corretos **por inteiro**: `1.5` não vira
`1`, `10abc` não vira `10`, e `nan`, `inf` e números que estouram o tipo são recusados.

| Entrada | Faixa aceita |
|---|---|
| ms reais por segundo simulado | 0,001 a 60.000 |
| capacidade do spool | inteiro de 1 a 100.000 |
| espera por vaga | 0 a 1.000.000 s simulados |
| heartbeat, limite DEGRADED, timeout OFFLINE | 0,001 a 1.000.000 s simulados |
| heartbeats para recuperar | inteiro de 1 a 1.000 |
| eventos guardados em memória | inteiro de 1 a 1.000.000 |
| intervalo da exportação | 0,001 a 86.400 s reais |
| limite de falhas | qualquer inteiro (**0 ou negativo = sem limite**) |
| velocidade da impressora | 0,001 a 10.000 pág/s |
| páginas por trabalho | inteiro de 1 a 100.000 |
| intervalo antes do envio | 0 a 1.000.000 s simulados |
| pedidos por processo | até 10.000 |
| nomes (arquivo, processo, impressora, worker) | até 255 bytes, sem caracteres de controle |
| `carga` | até 200 processos × 200 trabalhos × 500 páginas |
| `monitor` | 0 a 3.600 s reais |

Alguns diálogos da GUI usam faixas **menores**, por conforto (ex.: velocidade de 0,1 a 100). Eles nunca
aceitam algo que o núcleo recuse.

Por que esses limites?
* **Durações:** o maior tempo possível (60.000 ms × 1.000.000 s ≈ 1,9 ano) cabe com folga no
  `steady_clock`. Converter um número maior do que ele aceita seria comportamento indefinido. Como última
  proteção, o `Relogio` limita qualquer espera a 1 ano real.
* **Capacidade e carga:** são os limites que a GUI já usava. Cada processo da carga é uma thread.
* **Nomes:** cada evento ocupa uma linha do log. Uma quebra de linha num nome criaria uma linha falsa.

O núcleo confere tudo de novo: `PrintFlow` lança `std::invalid_argument` se a configuração for inválida,
e `criarProcesso`, `adicionarImpressora` e `adicionarWorker` devolvem 0 (a CLI e a GUI mostram o motivo
com as funções de `Validacao.hpp`). Na linha de comando, o texto é convertido em número no `main` e a
faixa é conferida pelo construtor do `PrintFlow`; os dois erros saem com código 2. Na GUI, a nova
simulação é criada e iniciada **antes** de a atual ser encerrada: se ela falhar, a atual continua.
Testes: cenário 22 e o autoteste da GUI.

## 6. Log e arquivo do Prometheus

* **Falha ao iniciar:** se o log ou o arquivo do Prometheus pedido não puder ser gravado, `iniciar()`
  lança uma exceção com o motivo e não cria nenhuma thread. A CLI mostra o erro e sai com código 3.
* **Substituição segura:** a exportação grava um arquivo temporário (`<destino>.tmp`), confere a gravação
  e o fechamento e só então o renomeia para o destino. Se algo falhar, o arquivo anterior fica como estava
  e o temporário é apagado. Exportações do mesmo `PrintFlow` acontecem uma por vez (`mutexArquivo`), então
  o nome fixo do temporário não causa disputa. Dois `PrintFlow` exportando para o **mesmo** arquivo não são
  suportados. O final `.tmp` evita que coletores que só leem `*.prom` usem o temporário.
* **Diferença entre sistemas:** no Windows, a troca **falha** se outro programa estiver com o destino aberto
  sem permitir a substituição. O conteúdo anterior é mantido, e a próxima exportação periódica tenta de
  novo. No Linux, a troca funciona mesmo com o arquivo aberto, e quem já o abriu continua lendo a versão
  antiga. O PrintFlow não força a gravação no disco (`fsync`), então uma **queda de energia** ainda pode
  perder a última exportação.
* **Programa fechado à força:** se isso ocorrer no meio de uma exportação, um `.tmp` pode ficar na pasta.
  Pode apagá-lo.
* **Acentos no caminho (Windows):** o caminho do Prometheus é interpretado como UTF-8. Digitado na linha de
  comando do Windows, um caminho com acentos chega em outra codificação: a exportação falha com uma
  mensagem (código 3) e nenhum arquivo é criado. Use só caracteres ASCII nos caminhos.
* **Falhas periódicas:** só o início de cada sequência de falhas vira evento, para não inundar o log.
* **Falha no meio do log:** se a gravação do log falhar depois de aberto (por exemplo, disco cheio), o log
  para de ser gravado e a simulação continua normalmente.

Teste: cenário 23.
