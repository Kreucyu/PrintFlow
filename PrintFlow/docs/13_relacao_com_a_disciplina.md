# 13 · Relação com a disciplina

## 1. Tabela teoria × implementação

| Assunto (material da disciplina) | Aplicação no PrintFlow | Onde ver |
|---|---|---|
| Dispositivos de I/O (lentos, não compartilháveis) | impressora com velocidade em pág/s, um trabalho por vez | `Impressora` |
| Buffering e **Spooling** ("impressão em disco") | fila intermediária entre processos e impressoras | `Spooler` |
| Processos | clientes que enviam trabalhos (representados por threads) | `Processo` |
| PCB | campos de controle do trabalho (id, estado, tempos), como **analogia** | `TrabalhoImpressao` |
| Estados e transições (dispatch, interrupção) | PRONTO → IMPRIMINDO → CONCLUÍDO; IMPRIMINDO → PRONTO | `retirarProximoTrabalho`, `devolverTrabalho` |
| Threads | processos, impressoras, escalonador, verificador de saúde | `std::thread` em cada um |
| Comunicação via buffer (gravador/leitor) | processo grava na fila, escalonador lê | `Spooler::fila` |
| Região crítica, exclusão mútua | proteção da fila, do registro e dos estados | `mutexFila`, `mutexRegistro`, mutex da impressora |
| Semáforos P/V; semáforos contadores "vazio/cheio" | `vagas` e `trabalhosProntos` | `Spooler` |
| Mutex = semáforo iniciado em 1 | `std::mutex` + `lock_guard` | todas as classes com estado compartilhado |
| Monitores (Wait/Signal) | `std::condition_variable` (`wait`/`notify`) | impressora, registro, processo, verificador |
| Produtor-consumidor (sincronização condicional) | processos produzem, escalonador consome, espera quando cheio/vazio | `enviarTrabalho` / `aguardarTrabalhoPronto` |
| Deadlock: 4 condições, prevenção | ordem fixa de travas (quebra a espera circular); exemplo isolado | doc 05; `exemplos/deadlock_didatico.cpp` |
| Escalonamento FIFO, turnaround | FIFO de despacho; espera, retorno e tempo total | `Escalonador`, `Relatorio` |
| SJF e starvation | modo experimental para comparação | `--sjf`, cenário 15 |
| Vários processadores com fila única exigem exclusão mútua no escalonador | várias impressoras, uma fila, travas no despacho | `Escalonador::executar` |
| Interrupções (assíncronas, tratadas por rotina) | remoção/falha acorda a thread no meio da página | `Impressora::executar` → `imprimirPaginas` (`cv.wait_until`) e `Impressora::interromper` |
| Timer de hardware (gera eventos periódicos) | relógio simulado; heartbeat periódico | `Relogio`, `VerificadorDeSaude` |
| Cliente-servidor | processos (clientes) × Spooler (servidor) | doc 02 |
| Criação/término de subprocessos (FORK/JOIN) | criar threads e esperar com `join` | `iniciar`/`aguardarTermino` |
| Processos I/O-bound | o processo "gasta" o tempo esperando I/O; o spool o libera | `Processo` |

## 2. Distinções importantes (para não errar na arguição)

**O PrintFlow não é um sistema operacional.** É um programa comum, em modo usuário, que **simula**
mecanismos de SO. Não há kernel, chamadas de sistema próprias nem acesso a hardware.

**Um trabalho de impressão não é um processo.** A comparação com o PCB é **didática**:

| PCB (processo real) | TrabalhoImpressao (simulador) |
|---|---|
| contexto de hardware (PC, SP, registradores) | não tem: um trabalho não executa instruções |
| espaço de endereçamento | não tem |
| identificação (PID), estado, prioridade | id, estado (sem prioridade, como pede a especificação) |
| tempos/contabilidade | chegada, início, fim, espera acumulada |
| criado e escalonado pelo SO | criado pelo Spooler e "escalonado" pelo Escalonador do simulador |

**O "Processo" do PrintFlow é uma thread.** Ele representa um processo do usuário, mas todos compartilham a
mesma memória (por isso precisam de exclusão mútua). Processos reais teriam memória separada e
precisariam de outro mecanismo de comunicação (ex.: troca de mensagens).

**Os workers são simulados.** Não existe rede nem outra máquina: o heartbeat é simulado dentro do mesmo
programa. A arquitetura só **imita** a organização de um sistema distribuído.

**A interrupção é uma analogia.** Uma interrupção de hardware é um sinal elétrico tratado pela CPU. No
PrintFlow é uma flag (`pedidoDeInterrupcao`) com um `notify` que acorda a thread da impressora antes do
prazo. O efeito lógico é parecido: parar o que estava fazendo, salvar o progresso e tratar o evento.

## 3. Assuntos da disciplina que NÃO aparecem (e tudo bem)

Gerência de memória (paginação, segmentação, memória virtual), sistemas de arquivos, algoritmo do
banqueiro, sistemas embarcados. Não fazem parte do problema de spooling da especificação, e forçá-los no
projeto só aumentaria a complexidade.
