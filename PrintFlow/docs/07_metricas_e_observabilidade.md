# 07 · Métricas, observabilidade e validação do checkpoint

## 1. O relógio da simulação

* `Relogio::agora()` = tempo real decorrido ÷ `msReaisPorSegundoSimulado`.
* Padrão: **1 s simulado = 100 ms reais** (a simulação anda 10× mais rápido). Mude com `--ms-por-segundo`.
* Uma página numa impressora de `v` pág/s leva `1/v` segundo **simulado**.
* **Toda métrica usa só tempo simulado.** O horário de parede aparece apenas nos logs, como informação extra.
  Os dois nunca se misturam numa conta.

### Precisão
A impressora calcula o **prazo absoluto** de cada página (`prazo += duracaoDaPagina`) e usa
`wait_until(prazo)`. Assim, os atrasos do sistema operacional não se acumulam página após página. Ainda
existe um pequeno atraso por **trabalho** (o SO acorda a thread um pouco depois do prazo). No Windows,
`main.cpp` pede resolução de 1 ms ao temporizador (`timeBeginPeriod(1)`) para reduzir esse efeito.

## 2. Fórmulas (todas em segundos simulados)

Para cada trabalho concluído:

```
espera  = soma de todos os períodos em PRONTO
          (sem interrupção: espera = início - chegada)
retorno = fim - chegada                       (turnaround)
```

Para o conjunto (em `calcularResumo`, `src/monitoramento/Relatorio.hpp`):

```
espera média  = Σ espera  / n
retorno médio = Σ retorno / n
tempo total   = (maior fim) - (menor chegada)
throughput    = concluídos / tempo simulado decorrido × 60   (trabalhos por minuto simulado)
utilização    = tempo com trabalho / tempo de vida da impressora
```

**Trabalho interrompido:** cada vez que volta para a fila, `entrouNaFilaEm` recomeça. Quando sai de novo,
o novo período é somado em `esperaAcumulada`. O retorno também inclui o tempo perdido na impressora
removida, porque é "da chegada ao fim".

**Trabalho reenviado da DLQ:** o tempo que passou na DLQ não conta como espera (não estava PRONTO), mas
conta no retorno (o trabalho continuava pendente para o usuário).

## 3. Validação do checkpoint, passo a passo

Cinco trabalhos chegam juntos (t = 0): J1 = 30, J2 = 2, J3 = 60, J4 = 4, J5 = 12 páginas.

### Cenário A: só a impressora A (2 pág/s)

| Job | Pág | Duração | Início | Fim | Espera | Retorno |
|---|---|---|---|---|---|---|
| J1 | 30 | 15 | 0 | 15 | 0 | 15 |
| J2 | 2 | 1 | 15 | 16 | 15 | 16 |
| J3 | 60 | 30 | 16 | 46 | 16 | 46 |
| J4 | 4 | 2 | 46 | 48 | 46 | 48 |
| J5 | 12 | 6 | 48 | 54 | 48 | 54 |
| | | | | | **125 / 5 = 25,0** | **179 / 5 = 35,8** |

Tempo total = 54 − 0 = **54**.

### Cenário B: A (2 pág/s) e B (1 pág/s)

| Job | Impressora | Por quê | Início | Fim | Espera | Retorno |
|---|---|---|---|---|---|---|
| J1 | A | t=0: A e B livres → a mais rápida (A) | 0 | 15 | 0 | 15 |
| J2 | B | t=0: só B livre | 0 | 2 | 0 | 2 |
| J3 | B | t=2: B fica livre; J3 é o próximo da fila | 2 | 62 | 2 | 62 |
| J4 | A | t=15: A fica livre | 15 | 17 | 15 | 17 |
| J5 | A | t=17: A fica livre | 17 | 23 | 17 | 23 |
| | | | | | **34 / 5 = 6,8** | **119 / 5 = 23,8** |

Tempo total = 62 − 0 = **62**.

> Observação para a apresentação: com duas impressoras a espera média cai muito (25,0 → 6,8), mas o
> **tempo total piora** (54 → 62). O motivo é que J3 (60 páginas) pegou a impressora **lenta**, porque
> era a única livre em t=2. O FIFO com "a mais rápida livre" é uma regra **gulosa**: decide com o que tem
> no momento e não espera a impressora rápida ficar livre.

### Como o projeto valida

* **Cenário 15 (determinístico):** `simularDeterministico` é uma simulação de eventos discretos. O
  relógio é uma variável que salta de evento em evento e o sistema usa **as mesmas funções**
  `Escalonador::escolherTrabalho`, `Escalonador::escolherImpressora` e `calcularResumo`. Resultado:
  **exatamente** 25,0 / 35,8 / 54 e 6,8 / 23,8 / 62, além da atribuição J1→A, J2→B, J3→B, J4→A, J5→A.
* **Cenário 16 (threads reais, relógio 1 s = 50 ms):** o sistema completo. Os números ficam muito
  próximos e a diferença vem do SO, que acorda as threads com atraso de milissegundos. A tolerância
  aceita é ±1,0 s nas médias e ±2,0 s no tempo total. Diferenças medidas nesta máquina (Windows 10):
  de **0,03 a 0,15 s** no build MSYS2 e de **0,1 a 0,94 s** no build WinLibs, sempre dentro da tolerância.
  A diferença cresce a cada trabalho da mesma impressora (o atraso de acordar a thread se soma), por isso
  o tempo total é o número que mais se afasta.
* **Nada foi forçado:** nenhum número do checkpoint está escrito no código do sistema; eles só aparecem
  nos testes, como valor esperado.

### Comparação com SJF (só ilustração, `--sjf`)

| | Espera média | Retorno médio | Tempo total |
|---|---|---|---|
| A, FIFO | 25,0 | 35,8 | 54 |
| A, SJF | 7,4 | 18,2 | 54 |
| A+B, FIFO | 6,8 | 23,8 | 62 |
| A+B, SJF | 2,4 | 16,6 | 37 |

O SJF é melhor nas médias, mas pode deixar um trabalho grande esperando para sempre (starvation). Por
isso o checkpoint pede FIFO, e o SJF fica só como modo experimental.

## 4. Observabilidade: eventos (logs) × métricas

| | Evento (log) | Métrica |
|---|---|---|
| O que é | "aconteceu X às hh:mm:ss com Y" | um número que resume o sistema |
| Exemplo | `TRABALHO_CONCLUIDO J3 'catalogo.pdf' concluído na Laser-A` | `printflow_jobs_completed_total 42` |
| Para quê | entender **um** caso (depurar, auditar) | ver **tendências** e saúde (painel, alertas) |
| Onde | `Monitoramento::eventos` (memória), `--log arquivo`, comando `eventos` | `calcularMetricas`, painel, Prometheus |

Cada evento tem: número de sequência, **data e hora** de parede, tempo simulado, **tipo**, **origem**
(identificador relacionado: J12, Impressora A, worker-1, P3) e **mensagem**.

## 5. Lista de métricas

**Contadores** (vêm dos eventos; nunca diminuem):

| Métrica | Nome Prometheus |
|---|---|
| trabalhos recebidos | `printflow_jobs_received_total` |
| trabalhos concluídos | `printflow_jobs_completed_total` |
| trabalhos com falha (DLQ) | `printflow_jobs_failed_total` |
| trabalhos rejeitados | `printflow_jobs_rejected_total` |
| interrupções | `printflow_job_interruptions_total` |
| devoluções à fila (recuperações de trabalho) | `printflow_jobs_requeued_total` |
| quedas de worker | `printflow_worker_failures_total` |
| recuperações de worker | `printflow_worker_recoveries_total` |
| páginas impressas | `printflow_pages_printed_total` |

**Medidores** (vêm do estado atual):

| Métrica | Nome Prometheus |
|---|---|
| tamanho da fila / pico | `printflow_queue_size` / `printflow_queue_peak` |
| trabalhos pendentes (fila + imprimindo) / capacidade | `printflow_spool_pending_jobs` / `printflow_spool_capacity` |
| trabalhos em execução | `printflow_jobs_in_progress` |
| tamanho da DLQ | `printflow_dlq_size` |
| impressoras ativas / ocupadas / com falha | `printflow_active_printers` / `printflow_busy_printers` / `printflow_failed_printers` |
| workers ativos / indisponíveis | `printflow_active_workers` / `printflow_unavailable_workers` |
| espera média / retorno médio | `printflow_wait_time_avg_seconds` / `printflow_turnaround_time_avg_seconds` |
| throughput | `printflow_throughput_jobs_per_minute` |
| estado de cada worker | `printflow_worker_status{worker,state}` (1 no estado atual) |
| idade do heartbeat | `printflow_worker_heartbeat_age_seconds{worker}` |
| utilização / ocupada / páginas por impressora | `printflow_printer_utilization{printer,worker}`, `printflow_printer_busy`, `printflow_printer_pages_printed_total` |

O comando `monitoramento off` desliga o registro: o sistema continua imprimindo, mas os contadores
param. Isso prova que **o monitoramento só observa**.

## 6. Prometheus e Grafana (opcional)

Não implementamos um servidor HTTP (ver doc 01). Em vez disso:

* `prometheus` (comando) mostra as métricas no formato texto do Prometheus;
* `prometheus metricas.prom` grava em arquivo;
* `--prometheus caminho/printflow.prom` regrava o arquivo periodicamente (thread de exportação; gravação
  num arquivo temporário seguida de *rename*, para o leitor nunca ver um arquivo pela metade).

Para ver no Grafana, use o **textfile collector** do `node_exporter` (Linux) ou do `windows_exporter`
(Windows), apontando para a pasta do `.prom`. Os passos e um dashboard pronto estão em `dashboards/`.
**Não é necessário para a apresentação:** o painel do terminal (`monitor`) já mostra as mesmas informações.
