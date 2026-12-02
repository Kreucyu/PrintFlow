# 04 · Fluxo de execução

## 1. A vida de um trabalho (caminho normal)

Exemplo: `imprimir relatorio.pdf 10` com uma impressora A de 2 pág/s livre.

```
 Thread do Processo        Spooler                  Thread do Escalonador        Thread da Impressora A
 ──────────────────        ───────                  ─────────────────────        ──────────────────────
 (1) criada                                          dormindo em                  dormindo em cv.wait
 (2) monta o pedido                                  DOWN(trabalhosProntos)       (sem trabalho)
 (3) enviarTrabalho ──────> DOWN(vagas)
                            (4) trava mutexFila,
                                cria J1 (id, chegada)
                            (5) inserirNaFila (no fim)
                                solta mutexFila
                                evento TRABALHO_RECEBIDO
                            (6) UP(trabalhosProntos) ──> acorda!
 continua rodando                                    (7) espera impressora livre
 (não espera imprimir)                                   (cvImpressoraLivre)
                                                         escolhe a mais rápida: A
                            <── retirarProximoTrabalho  (FIFO: o da frente)
                                PRONTO -> IMPRIMINDO
                                                     (8) atribuirTrabalho ──────> acorda!
                                                         evento TRABALHO_INICIADO  (9) IMPRIMINDO
                                                     volta ao DOWN                 (10) página 1: wait_until(prazo)
                                                                                        confirma página
                                                                                        ... página 10
                            (11) concluirTrabalho <──────────────────────────────── solta a trava e entrega
                                 IMPRIMINDO -> CONCLUIDO
                                 UP(vagas)
                            (12) evento TRABALHO_CONCLUIDO                          avisarQueFicouLivre()
                            (13) métricas: concluídos, espera, retorno, páginas      volta a dormir
```

### Os 13 passos, com o código

1. **O processo é criado.** `PrintFlow::criarProcesso` cria um `Processo` e chama `iniciar()`, que registra
   `PROCESSO_CRIADO` e cria a thread (`Processo::executar`).
2. **O processo gera um trabalho.** Em `Processo::executar`, para cada `PedidoDeImpressao` ele espera o
   intervalo (`cv.wait_for`, interrompível) e chama `spooler.enviarTrabalho(...)`.
3. **O trabalho chega ao Spooler.** `Spooler::enviarTrabalho`, PASSO 1: **DOWN(`vagas`)**. Se houver vaga,
   segue na hora; se o spool estiver cheio, aplica o backpressure (doc 06).
4. **O Spooler registra o trabalho.** PASSO 2, com `mutexFila` travado: confere que o sistema não está
   encerrando, gera o `id` e marca `chegada = relogio.agora()`.
5. **O trabalho entra na fila.** `inserirNaFila(novo)`: estado `PRONTO`, posição pela ordem de chegada (um
   trabalho novo tem o maior id, então entra no fim). Atualiza `ocupacao` e picos. Solta o mutex e registra
   `TRABALHO_RECEBIDO`.
6. **O semáforo sinaliza.** PASSO 3: **UP(`trabalhosProntos`)**. O escalonador, que estava dormindo em
   `aguardarTrabalhoPronto()` (DOWN), acorda. O processo **não espera** a impressão e segue rodando.
7. **O escalonador identifica o próximo trabalho.** No laço de `Escalonador::executar`:
   `gerenciador.aguardarImpressorasLivres()` dorme em `cvImpressoraLivre` se não houver impressora livre e
   volta com a trava do registro fechada e a lista das livres. O escalonador chama `escolherImpressora` (a mais rápida).
   Depois `spooler.retirarProximoTrabalho` tira o da **frente** (`escolherTrabalho` → 0 no FIFO), soma a
   espera e muda para `IMPRIMINDO`.
8. **Uma impressora recebe o trabalho.** Registra `TRABALHO_INICIADO` e chama
   `impressora->atribuirTrabalho(t)`, que guarda o trabalho em `trabalhoAtual` e faz `cv.notify_one()`.
9. **A impressora começa a processar.** Em `Impressora::executar`, o `cv.wait(...)` retorna porque agora
   `trabalhoAtual` tem valor.
10. **O progresso é atualizado.** Para cada página: `cv.wait_until(prazo, pedidoDeInterrupcao)`. Se o prazo
    passar sem interrupção e com comunicação, a página é **confirmada** (`paginasRestantes--`,
    `contarPaginaImpressa()`).
11. **O trabalho é concluído.** Com `paginasRestantes == 0`, a impressora tira o trabalho de si, volta a
    `DISPONIVEL`, **solta a trava** e chama `spooler.concluirTrabalho(t)`: `CONCLUIDO`, `fim = agora`, vai
    para `concluidos`, **UP(`vagas`)** (pode acordar um processo esperando vaga).
12. **O monitoramento registra.** `TRABALHO_CONCLUIDO` com espera e retorno. A impressora chama
    `avisarQueFicouLivre()`, que acorda o escalonador se houver mais trabalho.
13. **As métricas são atualizadas.** Não há código "empurrando" métricas: quando o painel pede, o
    `calcularMetricas` conta os eventos e calcula as médias a partir da lista `concluidos`.

## 2. Impressora removida no meio da impressão (interrupção)

```
 Interface: rm-impressora 1
   └─> GerenciadorImpressoras::removerImpressora(1, imediata)
         (a) trava mutexRegistro
             tira a impressora do worker            <- o escalonador já não a enxerga
             coloca na lista `saindo`               <- o encerramento ainda consegue alcançá-la
             solicitarEncerramento(REMOCAO)         <- estado ENCERRANDO, pedidoDeInterrupcao, notify
         (b) solta mutexRegistro
         (c) join() ........................ espera a thread da impressora terminar
                                                 Thread da impressora:
                                                   wait_until acorda ANTES do prazo (interrompida)
                                                   a página em andamento NÃO é confirmada
                                                   tira o trabalho de si (com paginasRestantes atual)
                                                   solta a trava
                                                   evento TRABALHO_INTERROMPIDO
                                                   spooler.devolverTrabalho(t, REMOCAO):
                                                       interrupcoes++ (falhas NÃO muda)
                                                       IMPRIMINDO -> PRONTO, entrouNaFilaEm = agora
                                                       volta na posição da ordem de chegada (frente)
                                                       UP(trabalhosProntos)  -> escalonador acorda
                                                   estado ENCERRANDO -> sai do laço -> thread termina
         (d) join retorna; sai da lista `saindo`; evento IMPRESSORA_REMOVIDA
```

O escalonador acorda (UP), espera uma impressora livre e entrega o trabalho, **com as páginas que
faltam**, para a próxima impressora. A espera desse segundo período entra em `esperaAcumulada`.

**Remoção graciosa** (`rm-impressora 1 graciosa`): igual, mas sem `pedidoDeInterrupcao`. A impressora
termina o trabalho atual, conclui normalmente e só então sai. O `join` espera esse término.

## 3. Worker falha (heartbeat)

```
 t0       falhar-worker 1  -> falhaSimulada = true; impressoras sem comunicação
          (as páginas param de ser confirmadas; o Core ainda não sabe)
 t0+...   VerificadorDeSaude: o worker não "manda" heartbeat; o atraso cresce
 atraso > limiteDegradado -> DEGRADED   (não recebe trabalhos novos)
 atraso > timeoutOffline  -> OFFLINE    -> mudarEstadoDoWorker:
                                           cada impressora: registrarFalha(FALHA_DO_WORKER)
                                           -> interrompe -> devolverTrabalho: falhas++
                                           -> trabalhos voltam para a fila (ou DLQ)
 recuperar-worker 1 -> falhaSimulada = false
 próximo heartbeat   -> RECOVERING (ainda sem trabalhos novos)
 N heartbeats seguidos -> ONLINE -> impressoras reparadas -> notify -> escalonador volta a usá-las
```

## 4. Spool cheio (backpressure)

```
 Processo: enviarTrabalho
   try_acquire(vagas) falhou  -> evento FILA_CHEIA
   esperaMaximaPorVaga == 0  -> rejeita na hora              -> TRABALHO_REJEITADO, retorna "nada"
   esperaMaximaPorVaga  > 0  -> esperarVaga(): try_acquire_until em fatias de 50 ms até o limite
                                 conseguiu -> segue o caminho normal
                                 não conseguiu -> TRABALHO_REJEITADO ("nenhuma vaga abriu em X s")
                                 viu o encerramento -> TRABALHO_REJEITADO ("o sistema está sendo encerrado")
 Quem libera vaga: concluirTrabalho e o envio para a DLQ (UP(vagas)).
```

## 5. Falhas seguidas e DLQ

```
 falhar-impressora A  -> registrarFalha -> interrupção -> devolverTrabalho(FALHA_DA_IMPRESSORA)
                          falhas++ ; se falhas >= limiteDeFalhas:
                               estado FALHOU, motivoDaFalha, vai para a DLQ, UP(vagas)
                          senão: volta para a fila
 reenviar J7 -> reenviarDaDLQ: try_acquire(vagas), falhas = 0, volta para a fila, UP(trabalhosProntos)
```

## 6. Encerramento (`sair`)

```
 PrintFlow::encerrar                 (segura mutexCicloDeVida até o fim: outra chamada espera)
  1. processos: cancelar()           -> acorda quem está em cv.wait_for entre envios
  2. spooler.encerrar()              -> o CORTE, com mutexFila: nada novo entra na fila;
                                        UP(trabalhosProntos) acorda o escalonador.
                                        Quem espera vaga percebe o corte em até 50 ms (doc 05)
     join dos processos
  3. verificador.encerrar()          -> notify + join
  4. gerenciador.encerrar()          -> cada impressora (registrada ou saindo): solicitarEncerramento(ENCERRAMENTO);
                                        quem imprimia devolve o trabalho à fila; acorda o escalonador;
                                        join de todas
  5. join do escalonador             -> ele viu a lista de livres vazia (encerramento) e saiu
  6. thread de exportação (se houver): notify + join; ela faz uma última exportação antes de sair
 Resultado: nenhuma thread viva; trabalhos não concluídos continuam na fila (cenários 14 e 17 a 19).
```
