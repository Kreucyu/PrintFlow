# 01 · Análise de requisitos, decisões e plano

Este documento responde à "primeira ação" pedida: o que é obrigatório, o que a disciplina exige,
o que foi acrescentado, o que foi descartado, quais conflitos apareceram e como foram resolvidos.

Hierarquia usada em todas as decisões:

1. **Especificação do projeto** (PDF do simulador de spooling): fonte funcional principal.
2. **Material da disciplina** (`Sistemas Operacionais.pdf`): referência teórica.
3. **Extensões do prompt** (workers, falhas, observabilidade): só entram se não quebrarem 1 e 2.

---

## 1. Funcionalidades OBRIGATÓRIAS (especificação)

| # | Requisito da especificação | Onde está no código |
|---|---|---|
| 1 | Criar jobs (processo, arquivo, nº de páginas) | `Spooler::enviarTrabalho` cria o `TrabalhoImpressao` |
| 2 | Fila única compartilhada por todas as impressoras | `Spooler::fila` (um único `std::deque`) |
| 3 | Cadastrar e remover impressoras com a simulação rodando, sem perder job | `GerenciadorImpressoras::adicionarImpressora` / `removerImpressora` |
| 4 | FIFO; com várias livres, a mais rápida pega o job | `Escalonador::escolherTrabalho` (frente da fila) e `Escalonador::escolherImpressora` |
| 5 | Cada processo e cada impressora é uma thread | `Processo::executar` e `Impressora::executar` |
| 6 | Relatório: espera média, retorno médio, tempo total | `calcularResumo` em `monitoramento/Relatorio.hpp` |
| 7 | Job guarda id, processo, arquivo, total, restantes, chegada, início, fim | `struct TrabalhoImpressao` |
| 8 | Impressora guarda nome, velocidade e job atual | `class Impressora` |
| 9 | Estados PRONTO → IMPRIMINDO → CONCLUÍDO, e IMPRIMINDO → PRONTO na remoção | `EstadoTrabalho`; transições no Spooler |
| 10 | Fila protegida (duas threads nunca pegam o mesmo job) | `mutexFila` + o job é *movido* para fora da fila |
| 11 | Impressora sem trabalho espera job novo (produtor-consumidor) | semáforo `trabalhosProntos` + variáveis de condição |
| 12 | Log de eventos e visão da fila/impressoras a qualquer momento | `Monitoramento` + comandos `painel`, `fila`, `eventos` |
| 13 | Impressora adicionada entra livre e já pega o próximo job | `notify` em `cvImpressoraLivre` ao adicionar |
| 14 | Impressora removida ocupada: job volta com as páginas que faltam | `Impressora::solicitarEncerramento` + `Spooler::devolverTrabalho` |
| 15 | Sem impressoras: jobs esperam na fila | o Escalonador dorme em `aguardarImpressorasLivres` |
| 16 | Exemplo de validação (25,0 / 35,8 / 54 e 6,8 / 23,8 / 62) | cenários 15 (exato) e 16 (com threads) |

**Fica de fora pela especificação:** impressão real, interface gráfica, prioridades e gravação da fila em disco.
O PrintFlow respeita isso. Os arquivos de log/Prometheus são só saída de observação, não guardam a fila.

## 2. Conceitos da disciplina que PRECISAM aparecer

| Conceito (material da disciplina) | Como aparece no PrintFlow |
|---|---|
| Spooling (cap. 8: "Spooling: impressão em disco") | o Spooler inteiro |
| Dispositivos de I/O lentos e não compartilháveis | `Impressora` (1 trabalho por vez, velocidade em pág/s) |
| Estados de processo e PCB (cap. 1) | `EstadoTrabalho` e campos do `TrabalhoImpressao`. É uma **analogia** (ver doc 13) |
| Transições: dispatch, interrupção | PRONTO→IMPRIMINDO (`retirarProximoTrabalho`), IMPRIMINDO→PRONTO (`devolverTrabalho`) |
| Threads (cap. 1) | processos, impressoras, escalonador e verificador de saúde |
| Região crítica e exclusão mútua (cap. 2) | `mutexFila`, `mutexRegistro`, mutex de cada impressora |
| Semáforos P/V, mutex, semáforos contadores "vazio e cheio" (cap. 2) | `vagas` (vazio) e `trabalhosProntos` (cheio) |
| Produtor-consumidor (cap. 2) | processos produzem; escalonador/impressoras consomem |
| Monitores (Wait/Signal) | `std::condition_variable` (`wait`/`notify`) |
| Deadlock: 4 condições, prevenção (cap. 3) | ordem fixa de travas; exemplo isolado em `exemplos/` |
| Escalonamento FIFO, turnaround (cap. 4) | Escalonador + relatório |
| Fila única para várias CPUs exige exclusão mútua no escalonador (cap. 4) | uma fila para várias impressoras + travas |
| Interrupções (cap. 8) | remoção/falha "acorda" a thread da impressora no meio da página |
| Cliente-servidor (cap. 8) | processos são clientes; o Spooler é o servidor |

## 3. Funcionalidades ADICIONAIS: o que foi feito

| Extensão | Viável? | Decisão |
|---|---|---|
| Worker Nodes simulados (grupos de impressoras) | Sim | Feito. `struct Worker`, sem rede |
| Heartbeat e health check | Sim | Feito. `VerificadorDeSaude` (1 thread), estados ONLINE/DEGRADED/OFFLINE/RECOVERING |
| Falha de impressora (atolamento) | Sim | Feito. `falharImpressora` / `repararImpressora` |
| Progresso salvo por página | Sim | Feito. `paginasRestantes` só diminui na confirmação |
| Backpressure (capacidade da fila) | Sim | Feito. Semáforo `vagas`; rejeitar na hora ou esperar até um limite |
| Limite de falhas + DLQ + reenvio manual | Sim | Feito. Lista simples em memória |
| Remoção graciosa | Sim ("se sobrar tempo" na especificação) | Feito. `rm-impressora <id> graciosa` |
| Eventos, métricas e painel | Sim | Feito. `Monitoramento`, `Metricas`, `Painel` |
| Exportação Prometheus | Sim, **sem servidor HTTP** | Feito: arquivo no formato texto do Prometheus |
| Dashboard Grafana | Opcional | Modelo em `dashboards/` (não necessário para apresentar) |
| SJF experimental | Sim | Só para comparação; desligado por padrão (`--sjf`) |
| Exemplo de deadlock | Sim, isolado | `exemplos/deadlock_didatico.cpp` |

## 4. O que foi DESCARTADO (e por quê)

| Ideia | Por que ficou de fora |
|---|---|
| RabbitMQ / Redis / Kubernetes | O objetivo acadêmico é **implementar** a fila e a sincronização, não usar uma pronta. |
| TCP, sockets, workers em máquinas diferentes | Muito código de rede sem relação com a disciplina; o prompt proíbe como obrigatório. |
| Servidor HTTP para o Prometheus | Exigiria código de socket diferente no Windows e no Linux. O arquivo `.prom` + *textfile collector* do node_exporter/windows_exporter dá o mesmo resultado sem rede. |
| Interface gráfica | A especificação deixa de fora; o terminal colorido já mostra tudo. |
| Prioridades no fluxo principal | A especificação deixa de fora. |
| Gravar a fila em disco | A especificação deixa de fora. |
| Garantia "exatamente uma vez" | Impossível de prometer honestamente (ver doc 06). Garantimos "pelo menos uma vez" por página. |
| Strategy com hierarquia de classes para escalonamento | Só há duas políticas; um `if` é mais legível (ver `Escalonador.hpp`). |
| Uma fila por worker | Quebraria o FIFO **global** da especificação. |
| Uma thread de heartbeat por worker | Mais threads sem ganho didático; um único verificador simula o envio. |
| Retentativas automáticas com espera exponencial | Complexidade extra; a recuperação já acontece pela volta à fila. |

## 5. Conflitos encontrados e como foram resolvidos

1. **Capacidade da fila × devolução de trabalho interrompido.**
   Se a capacidade contasse só a fila, um trabalho interrompido poderia não ter vaga para voltar. Isso
   faria ele se perder (proibido) ou deixaria a thread que remove a impressora bloqueada esperando vaga
   (risco de deadlock).
   **Solução:** a vaga pertence ao trabalho do momento em que ele entra no spool até sair dele
   (concluído ou DLQ). A capacidade limita "trabalhos dentro do spool" (fila + imprimindo) e a volta para
   a fila nunca precisa esperar. É como no spool real: o arquivo fica no disco até ser impresso.

2. **Distribuição entre workers × FIFO global.**
   Distribuir "por worker" (cada worker com sua fila) faria um trabalho mais novo ser impresso antes de
   um mais velho que caiu em outro worker.
   **Solução:** a fila continua única. O escalonador sempre pega o trabalho da frente e escolhe a
   impressora mais rápida **entre todas** as livres dos workers ONLINE. O worker só influencia **quais
   impressoras estão disponíveis**.

3. **DLQ × "sem perder nenhum job".**
   **Solução:** remover impressora (regra da especificação) **nunca** conta como falha: o trabalho sempre
   volta para a fila. Só falhas (de impressora ou de worker), que são extensões, contam para a DLQ.
   Trabalho na DLQ não está perdido: fica visível, com o motivo, e pode ser reenviado.

4. **"Semáforo protege a fila" (especificação) × uso de mutex.**
   O material da disciplina define **mutex = semáforo iniciado com 1 usado para exclusão mútua**. Usamos
   `std::mutex` para a exclusão mútua e dois `std::counting_semaphore` para **contar** vagas e trabalhos
   prontos (os semáforos "vazio" e "cheio" da disciplina).

5. **Impressoras como consumidoras diretas × "a mais rápida pega o job".**
   Se cada impressora disputasse o semáforo sozinha, quem acordasse primeiro pegaria o trabalho, e não
   necessariamente a mais rápida.
   **Solução:** o **Escalonador** (uma thread) é o consumidor da fila e decide qual impressora recebe cada
   trabalho, exatamente como a especificação descreve ("quem escolhe a impressora de cada job é o escalonador").

6. **Threads reais × números exatos da especificação.**
   Com threads, o SO acorda cada thread alguns milissegundos depois do prazo, então os tempos medidos
   ficam "quase" iguais.
   **Solução:** duas validações. O cenário 15 reproduz os números da especificação **exatamente** com uma simulação
   determinística que usa as mesmas funções de decisão do escalonador. O cenário 16 roda o sistema real e
   compara com tolerância. Não forçamos nenhum número (ver doc 07).

7. **Nomes das métricas no prompt (`printfow_...`).** Era um erro de digitação; usamos `printflow_...`.

8. **Estado extra do trabalho.** A especificação tem 3 estados. Acrescentamos `FALHOU` só para trabalhos na
   DLQ (extensão). O fluxo principal continua com PRONTO / IMPRIMINDO / CONCLUÍDO.

## 6. Decisões técnicas tomadas

| Decisão | Escolha | Motivo |
|---|---|---|
| Linguagem | C++20, só biblioteca padrão | pedido do projeto; `<semaphore>` é do C++20 |
| Quem possui um trabalho | sempre **um** dono (fila, impressora, concluídos ou DLQ); o objeto é movido, nunca compartilhado | elimina por construção "duas impressoras com o mesmo job"; dispensa `shared_ptr` |
| Despacho | uma thread de Escalonador | garante FIFO + "mais rápida" num único ponto de decisão |
| Travas | 1 mutex por componente; ordem fixa registro → (impressora ou fila) | prevenção de deadlock por ordem de aquisição |
| Espera | semáforos e variáveis de condição, **nunca** laço de verificação | sem busy waiting |
| Relógio | tempo real acelerado (`Relogio`), métricas só em tempo simulado | "relógio interno" da especificação; não mistura tempo de parede |
| Encerramento | ordem fixa: processos → spooler → verificador → escalonador → impressoras | nenhuma thread fica presa (cenário 14) |
| Padrões de projeto | só um **Observer mínimo** (ouvinte de eventos) | os outros não simplificariam nada |
| Interface | terminal com cores ANSI | a especificação exclui GUI; funciona em qualquer máquina |

## 7. Avaliação honesta da complexidade

* **Tamanho:** nesta versão (v3.1) o código inteiro está comentado de forma didática, com comparações com
  Java/C# e marcas `[SO: ...]` que ligam cada trecho ao conceito da disciplina (o guia de C++ e o mapa dos
  conceitos ficam no topo de `src/main.cpp`); estes documentos continuam valendo. Sem a GUI, são cerca
  de 4.400 linhas (sem contar linhas em branco). O **núcleo** que vocês precisam dominar (`modelos/`,
  `nucleo/`, `monitoramento/`) tem cerca de 2.000. `interface/` e `testes/` (cerca de 2.200 linhas) são
  código de apoio: basta saber o que fazem, não decorar cada linha.
* **Partes fáceis (Dia 1, manhã):** `TrabalhoImpressao`, `Relogio`, `Configuracao`, `Relatorio`, `Escalonador::escolher*`.
* **Partes centrais (Dia 1, tarde):** `Spooler` (semáforos), `Impressora::executar` (thread + interrupção),
  `Escalonador::executar`.
* **Partes delicadas (Dia 2):** `GerenciadorImpressoras` (ciclo de vida das threads e ordem das travas),
  `VerificadorDeSaude`, encerramento.
* **Onde costuma haver dúvida:** por que o `join` é feito fora da trava, o "aviso perdido" (lost wakeup),
  por que a vaga só é devolvida na conclusão e por que FIFO é ordem de **despacho**, não de término.
  Todos esses pontos estão explicados nos docs 05 e 09.
* **Conclusão:** é viável dominar o núcleo em 2 dias seguindo o plano do doc 12, desde que cada integrante
  rode os cenários e faça os exercícios de modificação, e não só leia.

## 8. Plano incremental (como o código foi organizado)

A implementação seguiu as etapas do prompt. Cada etapa corresponde a arquivos específicos, então dá
para estudar na mesma ordem:

| Etapa | Conteúdo | Arquivos |
|---|---|---|
| 1 | Arquitetura | este doc + doc 02 |
| 2 | Modelos e estados | `TrabalhoImpressao.hpp`, `Impressora.hpp`, `Worker.hpp`, `Processo.hpp` |
| 3 | Spooler (fila) | `Spooler.*` |
| 4 | Impressora e processamento | `Impressora.cpp` |
| 5 | Várias impressoras, FIFO + mais rápida | `Escalonador.*`, `SimulacaoDeterministica.*` |
| 6 | Concorrência (threads, semáforos) | semáforos no `Spooler`, threads em `Impressora`, `Processo`, `Escalonador` |
| 7 | Entrada e saída dinâmica | `GerenciadorImpressoras.*` |
| 8 | Workers | `Worker.hpp`, `GerenciadorImpressoras.*`, `VerificadorDeSaude.*` |
| 9 | Falhas e recuperação | `devolverTrabalho`, DLQ, `registrarFalha`, heartbeat |
| 10 | Observabilidade | `Monitoramento.*`, `Metricas.*`, `Painel.*` |
| 11 | Testes | `testes/Cenarios.*` |
| 12 | Documentação | `docs/` |

**Estado da verificação:** o código compila sem nenhum aviso com `g++ 16.2 -std=c++20 -Wall -Wextra`
(Windows, WinLibs e MSYS2). Os 16 cenários passam nos dois builds (`printflow --testes`).

**Evolução posterior: interface gráfica (Qt 6).** A GUI é uma camada de apresentação NOVA sobre o mesmo
núcleo, e a CLI foi preservada. Decisões, arquitetura, alterações mínimas no núcleo e validação estão no
[doc 14](14_interface_grafica.md).
