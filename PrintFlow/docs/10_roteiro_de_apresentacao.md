# 10 · Roteiro de apresentação (≈ 25 minutos)

Divisão sugerida: **Integrante 1** (problema, arquitetura, fila e escalonador), **Integrante 2**
(threads, semáforos, deadlock), **Integrante 3** (falhas, observabilidade, testes e conclusão). Todos
precisam saber responder sobre tudo (doc 11).

**Antes de começar:** compile (`compilar.bat`), abra **dois** terminais na pasta `PrintFlow`, aumente a
fonte do terminal e deixe o VS Code aberto em `src/nucleo/Spooler.cpp`. Rode `build\printflow.exe --testes`
uma vez antes da aula para confirmar que tudo passa nessa máquina.

**Apresentando com a GUI (`build-gui\printflow_gui.exe`)?** O roteiro é o mesmo; troque os comandos
pelos botões:

| Passo do roteiro | Na GUI |
|---|---|
| 3. tempos esperados | Impressoras > Adicionar (A 2 pág/s, B 1 pág/s); Trabalhos > Novo processo (`J1 30`, `J2 2`, `J3 60`, `J4 4`, `J5 12`); Dashboard e Trabalhos; Testes > cenário 15 |
| 4. semáforos | Spool: a ocupação é o semáforo `vagas`; a faixa mostra a ordem FIFO |
| 6. interrupção | Impressoras > selecionar a que imprime > Remover; Spool mostra "faltam X" em laranja |
| 7. workers | botão Demo; Workers > worker-2 > Simular falha (veja DEGRADED → OFFLINE) > Recuperar |
| 8. observabilidade | Dashboard (saúde, indicadores, gráficos e "Mostrar mais gráficos"), Eventos (filtro "Falha") |
| 9. testes | página Testes > Executar todos |

Extra que vale mostrar: clique em "Remover (graciosa)" numa impressora ocupada e mostre que a janela
continua respondendo enquanto o indicador "Executando..." aparece. Explique: quem espera é a thread
Executor, não a thread da tela (doc 14).

---

### 1. O problema (2 min) · Integrante 1
* **Mostrar:** o diagrama do README.
* **Explicar:** a impressora é lenta e não pode ser usada por dois processos ao mesmo tempo. Sem spool,
  o processo fica parado esperando a impressora. Com spool, ele entrega o arquivo e continua rodando.
* **Conceito:** dispositivos de I/O, spooling (material: "Spooling: impressão em disco").

### 2. Arquitetura (3 min) · Integrante 1
* **Mostrar:** `docs/02_arquitetura.md` (diagrama e mapa de threads).
* **Explicar:** processos só conhecem o Spooler (cliente-servidor); o Escalonador decide; impressoras em
  workers; o Monitoramento só observa. Dizer quantas threads existem e onde cada uma dorme.
* **Conceito:** threads, cliente-servidor, separação de responsabilidades.

### 3. Primeira execução + tempos esperados (4 min) · Integrante 1
* **Executar:**
  ```
  build\printflow.exe
  printflow> add-impressora A 2
  printflow> add-impressora B 1
  printflow> processo Exemplo J1:30 J2:2 J3:60 J4:4 J5:12
  printflow> monitor 8
  printflow> relatorio
  ```
* **O professor deve ver:** J1 na A, J2 na B, J3 na B em t≈2, J4 e J5 na A. Relatório com médias ≈ 6,8 / 23,8 / 62.
* **Depois:** `cenario 15` mostra os mesmos números **exatos**, calculados sem threads com as mesmas regras.
* **Explicar:** FIFO é a ordem de **despacho**; "a mais rápida livre" escolhe entre impressoras, nunca
  entre trabalhos. Por que o tempo total piorou com duas impressoras (J3 pegou a lenta; regra gulosa).
* **Conceito:** escalonamento FIFO, turnaround, tempo de espera.

### 4. Fila, semáforos e exclusão mútua (5 min) · Integrante 2
* **Mostrar código:** `Spooler::enviarTrabalho` (PASSO 1: DOWN(`vagas`); PASSO 2: `lock_guard`; PASSO 3:
  UP(`trabalhosProntos`)) e `Spooler::aguardarTrabalhoPronto` (DOWN).
* **Explicar:** os dois semáforos são o "vazio" e o "cheio" do produtor-consumidor; o mutex protege a
  região crítica. Valor inicial, onde ocorre P e V, quem bloqueia (tabela do doc 05).
* **Mostrar código:** `Impressora::executar`: `cv.wait` (espera condicional sem gastar CPU) e
  `cv.wait_until` por página.
* **Conceito:** semáforos P/V, mutex, região crítica, produtor-consumidor, monitores (wait/notify).

### 5. Deadlock (3 min) · Integrante 2
* **Executar:** `build\deadlock_didatico.exe` (no segundo terminal).
* **O professor deve ver:** na versão errada, as duas threads esperam uma pela outra (detectado pelo tempo
  limite); na versão certa, as duas terminam.
* **Explicar:** as 4 condições; o PrintFlow quebra a **espera circular** com a ordem fixa de travas
  (registro → impressora/fila → monitoramento); `join` sempre fora da trava; nenhum busy waiting.
* **Conceito:** deadlock, prevenção.

### 6. Interrupção: remover impressora ocupada (3 min) · Integrante 3
* **Executar:**
  ```
  printflow> imprimir tese.pdf 60
  printflow> impressoras              (anote o id da impressora que pegou a tese)
  printflow> rm-impressora <id>
  printflow> fila                     (tese.pdf com "retomado: faltam X/60")
  printflow> monitor 6
  printflow> eventos 8
  ```
* **O professor deve ver:** `TRABALHO_INTERROMPIDO` → `TRABALHO_DEVOLVIDO` → `TRABALHO_INICIADO` na outra
  impressora, **só com as páginas que faltavam**.
* **Explicar:** a remoção "acorda" a thread no meio da página (como uma interrupção de hardware); a página
  em andamento não conta; IMPRIMINDO → PRONTO; o trabalho volta para a frente (ordem de chegada).
* **Conceito:** interrupções, estados, progresso salvo por página.

### 7. Workers, heartbeat e falhas (3 min) · Integrante 3
* **Executar:**
  ```
  printflow> demo
  printflow> falhar-worker 2
  printflow> monitor 6              (ONLINE -> DEGRADED -> OFFLINE)
  printflow> recuperar-worker 2
  printflow> monitor 4              (RECOVERING -> ONLINE)
  ```
* **Explicar:** a detecção é por **timeout**, não por um único atraso; OFFLINE devolve os trabalhos com o
  progresso confirmado; "pelo menos uma vez" × "exatamente uma vez".
* **Opcional:** `cenario 11` (backpressure) e `cenario 12` (DLQ).
* **Conceito:** tolerância a falhas, timeout, backpressure, DLQ.

### 8. Observabilidade (2 min) · Integrante 3
* **Executar:** `metricas`, `prometheus`, depois `monitoramento off`, `imprimir x.pdf 5`, `relatorio`,
  `painel` e `monitoramento on`.
* **O professor deve ver:** com o monitoramento desligado, o trabalho é impresso normalmente (relatório
  muda), mas os contadores param.
* **Explicar:** log × métrica; contador × medidor; o monitoramento observa e não controla.

### 9. Escalabilidade e testes (2 min) · Integrante 3
* **Executar:** `carga 20 10` + `monitor 10` (200 trabalhos, várias impressoras).
* **Mostrar:** a saída do `--testes` rodado antes (são 24 cenários). Se der tempo, rode `cenario 13` ao vivo.
* **Explicar:** o cenário 13 coloca 8 produtores e 5 consumidores com caos e confere 80/80 trabalhos,
  ids únicos e soma exata de páginas; o cenário 14 prova o encerramento sem threads presas.

### 10. Conclusão (1 min) · todos
* O que foi cumprido da especificação (tabela do doc 01), as extensões e o que ficou de fora de propósito.
* Limitações honestas: simulador (não é um SO); relógio real com pequeno erro; "pelo menos uma vez".

---

## Plano B (se algo der errado ao vivo)

| Problema | O que fazer |
|---|---|
| Cores estranhas / caracteres quebrados | reinicie com `build\printflow.exe --sem-cores` |
| Tudo rápido demais para acompanhar | `build\printflow.exe --ms-por-segundo 300` |
| Um cenário de tempo falhou por pouco | explique a tolerância (doc 07) e mostre o cenário 15 (exato) |
| O programa travou | `Ctrl+C`, abra de novo e use `demo`. Explique que o encerramento normal é pelo `sair` |
