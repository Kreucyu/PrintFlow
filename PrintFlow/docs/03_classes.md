# 03 · As classes, uma a uma

Para cada classe: **(1)** responsabilidade, **(2-3)** atributos e o que representam, **(4-6)** métodos
importantes, o que fazem e quem chama, **(7)** quem depende dela, **(8)** o que acontece se ela for
removida, **(9)** o que acontece se um método importante for alterado, **(10)** conceitos de SO.

Ordem sugerida de estudo: TrabalhoImpressao → Processo → Spooler → Escalonador → Impressora →
Worker → GerenciadorImpressoras → VerificadorDeSaude → PrintFlow → Monitoramento → apoio.

---

## TrabalhoImpressao — `src/modelos/TrabalhoImpressao.hpp`

**1. Responsabilidade:** guardar tudo que o spool precisa saber sobre um pedido de impressão.

**2-3. Atributos**

| Atributo | Significado |
|---|---|
| `id` | número único, crescente; define a ordem de chegada |
| `idProcesso`, `nomeProcesso` | quem pediu |
| `nomeArquivo` | o que imprimir |
| `totalPaginas` | tamanho do trabalho |
| `paginasRestantes` | **progresso salvo por página**: só diminui quando uma página é confirmada |
| `estado` | PRONTO, IMPRIMINDO, CONCLUIDO (especificação) ou FALHOU (DLQ, extensão) |
| `chegada` | instante (simulado) em que entrou no spool |
| `inicio` | primeira vez que começou a imprimir (-1 = ainda não) |
| `fim` | instante da conclusão (-1 = ainda não) |
| `entrouNaFilaEm` | início do período atual em PRONTO (muda quando volta para a fila) |
| `esperaAcumulada` | soma de todos os períodos em PRONTO |
| `interrupcoes` | quantas vezes voltou da impressora para a fila |
| `falhas` | quantas dessas interrupções foram falhas (limite da DLQ) |
| `impressora` | impressora atual ou a última que o imprimiu |
| `motivoDaFalha` | texto explicando por que foi para a DLQ |

**4-6. Métodos:** `paginasImpressas()`, `tempoDeEspera()`, `tempoDeRetorno()`. Chamados pelo
`Relatorio`, pelo `Painel` e pelos testes.

**7. Dependem dela:** praticamente todas as classes (é o "dado" que circula).

**8. Se fosse removida:** não haveria o que enfileirar; o sistema não existe sem ela.

**9. Se alterar:** se `tempoDeEspera()` passar a devolver `inicio - chegada`, trabalhos interrompidos
teriam a espera **subestimada** (a segunda espera na fila sumiria) e as médias ficariam erradas.

**10. Conceitos:** PCB (analogia), estados de processo, transições.

---

## Processo — `src/modelos/Processo.hpp/.cpp`

**1. Responsabilidade:** representar um cliente que manda arquivos para imprimir (o **produtor**).

**2-3. Atributos**

| Atributo | Significado |
|---|---|
| `idProcesso`, `nomeProcesso` | identificação |
| `pedidos` | lista de `PedidoDeImpressao` (arquivo, páginas, intervalo antes de enviar) |
| `spooler`, `relogio`, `monitor` | referências aos serviços que ele usa |
| `mutex`, `cv`, `cancelado` | permitem cancelar o processo mesmo se ele estiver "dormindo" |
| `estado` (atômico) | CRIADO, EXECUTANDO ou ENCERRADO |
| `enviados`, `rejeitados` (atômicos) | resultado dos envios; a interface lê sem precisar de trava |
| `thread` | a thread do processo |

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `iniciar()` | registra o evento e cria a thread | `PrintFlow::criarProcesso` |
| `executar()` | **corpo da thread**: para cada pedido espera o intervalo e chama `spooler.enviarTrabalho` | a própria thread |
| `cancelar()` | liga `cancelado` e acorda a thread (`notify`) | `PrintFlow::encerrar`, destrutor |
| `aguardarTermino()` | `join` | `PrintFlow::encerrar`, destrutor |
| `foto()` | cópia do estado para a interface | `PrintFlow::foto` |

**7. Dependem dela:** `PrintFlow` (cria) e a interface (mostra).

**8. Se fosse removida:** ninguém produziria trabalhos; dava para chamar o Spooler direto da
interface, mas aí não haveria **várias threads produtoras** (requisito da especificação).

**9. Se alterar:** se `executar()` esperasse a impressão terminar antes de mandar o próximo, o processo
ficaria preso à impressora lenta, que é exatamente o problema que o spooling resolve. Se a espera entre
envios usasse `sleep` em vez de `cv.wait_for`, o encerramento ficaria lento (não daria para acordá-lo).

**10. Conceitos:** threads, produtor, cliente-servidor, processo I/O-bound (passa o tempo esperando).

---

## Spooler — `src/nucleo/Spooler.hpp/.cpp`  ★ núcleo

**1. Responsabilidade:** manter a **fila única** e sincronizar produtores (processos) com o consumidor
(escalonador). É o "servidor" que recebe os pedidos.

**2-3. Atributos**

| Atributo | Significado |
|---|---|
| `fila` (`std::deque`) | trabalhos PRONTO, mais antigo na frente |
| `concluidos` | trabalhos terminados (para o relatório) |
| `dlq` | trabalhos que falharam demais |
| `vagas` (`counting_semaphore`, início = capacidade) | lugares livres no spool (semáforo "vazio") |
| `trabalhosProntos` (`counting_semaphore`, início = 0) | trabalhos esperando na fila (semáforo "cheio") |
| `mutexFila` | exclusão mútua da região crítica (fila, listas, contadores) |
| `proximoId` | gerador de ids (dentro da região crítica) |
| `ocupacao`, `picoDaFila`, `picoDeOcupacao` | medidores |
| `encerrando` (atômico, só muda com `mutexFila`) | o "corte": depois dele nada novo entra na fila |

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `enviarTrabalho(...)` | DOWN(`vagas`); se o spool está cheio, espera (`esperarVaga`) → com `mutexFila`, insere se não estiver encerrando → UP(`trabalhosProntos`) | thread do **Processo** |
| `aguardarTrabalhoPronto()` | DOWN(`trabalhosProntos`): dorme até haver trabalho | thread do **Escalonador** |
| `retirarProximoTrabalho(...)` | tira o trabalho escolhido pela regra (FIFO = frente); PRONTO → IMPRIMINDO; fecha o período de espera. A fila nunca está vazia aqui: o DOWN em `trabalhosProntos` garante | **Escalonador** |
| `concluirTrabalho(t)` | IMPRIMINDO → CONCLUIDO; guarda em `concluidos`; UP(`vagas`) | thread da **Impressora** |
| `devolverTrabalho(t, motivo)` | IMPRIMINDO → PRONTO (volta na ordem de chegada) e UP(`trabalhosProntos`), **sem** mexer em `vagas`; ou → DLQ e UP(`vagas`) | thread da **Impressora** |
| `reenviarDaDLQ(id)` | DLQ → fila (se houver vaga e o sistema não estiver encerrando) | interface (`reenviar`) |
| `esperarVaga()` (privado) | tenta pegar a vaga em fatias de 50 ms; desiste no limite de espera ou quando vê o encerramento | `enviarTrabalho` |
| `inserirNaFila(t)` (privado) | insere na posição da ordem de chegada (id) e atualiza os picos | envio, devolução e reenvio |
| `sairDoSpool(...)` (privado) | o que concluir e ir para a DLQ têm em comum: guarda, `ocupacao--`, evento, UP(`vagas`) | `concluirTrabalho`, DLQ |
| `encerrar()` | faz o corte e dá **um** UP em `trabalhosProntos` para o escalonador acordar e sair | `PrintFlow::encerrar` |
| `foto()` | cópia de tudo para a interface | `PrintFlow::foto` |

**7. Dependem dela:** Processo, Escalonador, Impressora, PrintFlow.

**8. Se fosse removida:** processos teriam de falar direto com impressoras: cada processo esperaria a
impressora (sem spooling), não haveria FIFO global nem como devolver trabalhos interrompidos.

**9. Se alterar:**
* tirar o `lock_guard` de `enviarTrabalho` → dois processos podem ganhar o **mesmo id** e o `deque` pode
  se corromper (condição de corrida);
* trocar a busca de `inserirNaFila` por `push_back` → um trabalho interrompido iria para o **fim** da
  fila, ultrapassado por trabalhos mais novos (quebra o FIFO por chegada; cenário 24);
* devolver a vaga (`vagas.release`) ao **retirar** da fila em vez de ao concluir → a capacidade deixa de
  limitar o spool e a volta de um trabalho interrompido poderia não ter vaga (ver doc 01, conflito 1);
* verificar `encerrando` **fora** da trava da inserção → um trabalho pode entrar depois do corte
  (cenário 17, parte B);
* fazer `encerrar()` dar UP em `vagas` para acordar os produtores → sobram permissões e o spool passa a
  aceitar mais trabalhos do que a capacidade. Por isso o produtor espera em fatias de 50 ms e olha
  `encerrando` entre elas (doc 05).

**10. Conceitos:** spooling, buffer, região crítica, exclusão mútua, semáforos contadores (vazio/cheio),
produtor-consumidor, cliente-servidor, backpressure.

---

## Escalonador — `src/nucleo/Escalonador.hpp/.cpp`  ★ núcleo

**1. Responsabilidade:** decidir **qual** trabalho sai da fila (FIFO) e **para qual** impressora vai
(a mais rápida livre). Tem uma thread que faz isso em laço.

**2-3. Atributos:** `spooler`, `gerenciador`, `monitor` (com quem conversa), `politica` (FIFO por padrão),
`thread`.

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `escolherTrabalho(fila, politica)` *(estático, puro)* | FIFO: devolve 0 (a frente). SJF experimental: o de menos páginas | `Spooler::retirarProximoTrabalho`, `SimulacaoDeterministica` |
| `escolherImpressora(livres)` *(estático, puro)* | a de maior velocidade; empate → menor id | `executar`, `SimulacaoDeterministica` |
| `executar()` | laço da thread: 1) DOWN(`trabalhosProntos`) 2) `aguardarImpressorasLivres()` (volta com a trava do registro e a lista) 3) escolhe 4) retira da fila 5) entrega | a thread do escalonador |
| `iniciar()` / `aguardarTermino()` | cria / faz join da thread | `PrintFlow` |

**7. Dependem dela:** PrintFlow (cria), Spooler (usa a regra), SimulacaoDeterministica (usa as regras).

**8. Se fosse removida:** ninguém tiraria trabalhos da fila. Se cada impressora pegasse sozinha, a regra
"a mais rápida livre" deixaria de ser garantida (quem acordasse primeiro levaria).

**9. Se alterar:**
* `escolherImpressora` devolvendo a **mais lenta**: tudo continua funcionando, mas os tempos pioram e o
  cenário 4 e o cenário 15/B falham (a atribuição J1→A deixa de acontecer);
* `escolherTrabalho` devolvendo um índice qualquer: o FIFO quebra (cenários 2 e 9 falham);
* fazer o escalonador segurar `mutexFila` e depois pedir `mutexRegistro` (ordem invertida): risco de
  **deadlock** com outras threads que usam a ordem certa.

**10. Conceitos:** escalonamento FIFO, despacho (dispatch), escalonador único para vários "processadores"
(impressoras) com exclusão mútua, produtor-consumidor (é o consumidor da fila).

---

## Impressora — `src/modelos/Impressora.hpp/.cpp`  ★ núcleo

**1. Responsabilidade:** simular um dispositivo lento: imprimir um trabalho página por página, aceitar
interrupções e devolver o resultado ao Spooler.

**2-3. Atributos**

| Atributo | Significado |
|---|---|
| `idImpressora`, `nomeImpressora`, `paginasPorSegundo`, `idDoWorker` | imutáveis (lidos sem trava) |
| `avisarQueFicouLivre` | função recebida do gerenciador; acorda o Escalonador |
| `mutex`, `cv` | protegem o estado; a thread dorme em `cv` |
| `estado` | DISPONIVEL, IMPRIMINDO, COM_FALHA, ENCERRANDO (ENCERRANDO também diz à thread que ela deve terminar) |
| `trabalhoAtual` (`std::optional`) | o trabalho que está imprimindo (vazio = nenhum) |
| `pedidoDeInterrupcao` | "sinal" de interrupção e seu motivo |
| `comunicacaoOk` | o worker está respondendo? sem comunicação, páginas não são confirmadas |
| `paginasImpressas`, `trabalhosConcluidos`, `interrupcoes`, `tempoOcupado` | métricas |
| `mutexDoJoin` | só uma thread faz o `join` de cada vez (remoção e encerramento podem chamar juntos) |

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `executar()` | **corpo da thread**: espera trabalho → `imprimirPaginas` → `entregarTrabalho` | a própria thread |
| `imprimirPaginas(trava)` | uma página por vez com `cv.wait_until`; para na hora se chegar um pedido de interrupção | `executar` |
| `entregarTrabalho(trava)` | solta a trava, entrega ao Spooler (concluído ou devolvido) e avisa que ficou livre | `executar` |
| `atribuirTrabalho(t)` | guarda o trabalho, IMPRIMINDO, acorda a thread. Não precisa conferir nada: o Escalonador só escolhe impressoras DISPONIVEL e segura a trava do registro | Escalonador |
| `solicitarEncerramento(motivo)` | ENCERRANDO; se o motivo não for NENHUM, pede interrupção | GerenciadorImpressoras (remoção / encerramento) |
| `interromper(motivo)` (privado) | se há trabalho e nenhum pedido pendente, grava o motivo (o **primeiro** vale) e acorda a thread | encerramento, falha, perda de comunicação |
| `aguardarTermino()` | `join` | quem removeu a impressora **ou** `GerenciadorImpressoras::encerrar` |
| `registrarFalha(motivo)` | COM_FALHA e pede interrupção | GerenciadorImpressoras (falha de impressora ou worker OFFLINE) |
| `reparar()` | COM_FALHA → DISPONIVEL | GerenciadorImpressoras |
| `definirComunicacao(ok)` | liga/desliga a confirmação de páginas; se a impressora já está saindo e perde a comunicação, a remoção graciosa vira imediata | GerenciadorImpressoras (falha/recuperação de worker) |
| `estaDisponivel()`, `foto()` | consultas | Gerenciador, interface |

**7. Dependem dela:** Worker (dono), GerenciadorImpressoras, Escalonador.

**8. Se fosse removida:** não haveria consumidor final; nada seria impresso.

**9. Se alterar:**
* trocar `cv.wait_until` por `std::this_thread::sleep_for` → a remoção não interrompe mais na hora: a
  impressora só percebe no fim da página (ou do trabalho), e o join na remoção demora;
* chamar `spooler.concluirTrabalho` **antes** de `trava.unlock()` → a thread passa a segurar duas travas;
  hoje não há ciclo, mas qualquer mudança futura no Spooler poderia criar um deadlock;
* decrementar `paginasRestantes` **antes** de esperar o tempo da página → a página contaria antes de
  ser impressa, e uma interrupção perderia uma página de verdade.

**10. Conceitos:** dispositivo de I/O, driver, thread consumidora, interrupção, sincronização condicional,
progresso salvo por página (confirmação), não compartilhamento do dispositivo.

---

## Worker — `src/modelos/Worker.hpp`

**1. Responsabilidade:** agrupar impressoras e representar um "nó" com estado de saúde.

**2-3. Atributos:** `id`, `nome`, `estado` (ONLINE/DEGRADED/OFFLINE/RECOVERING), `ultimoHeartbeat`,
`falhaSimulada` ("a máquina caiu"), `impressoras` (`shared_ptr`: a impressora continua viva enquanto
alguém ainda espera a thread dela terminar).

**4-6. Métodos:** nenhum; é só um registro de dados. Quem lê e altera é o `GerenciadorImpressoras`,
sempre com a trava do registro.

**7. Dependem dela:** GerenciadorImpressoras.

**8. Se fosse removida:** voltaríamos ao modelo da especificação (lista simples de impressoras). O núcleo
continuaria funcionando; perderíamos heartbeat e falhas de nó.

**9. Se alterar:** se o gerenciador passar a oferecer impressoras de workers DEGRADED ao escalonador
(`listarLivres`), um worker com problema receberia trabalhos novos que provavelmente não terminaria
(porque sem comunicação as páginas não são confirmadas).

**10. Conceitos:** sistemas fracamente acoplados (analogia), tolerância a falhas.

---

## GerenciadorImpressoras — `src/nucleo/GerenciadorImpressoras.hpp/.cpp`  ★ núcleo

**1. Responsabilidade:** o **registro** de workers e impressoras: entrada e saída com a simulação rodando,
ciclo de vida das threads das impressoras, falhas e recuperações.

**2-3. Atributos:** `workers` (lista; cada um com as suas impressoras), `saindo` (impressoras já tiradas
do registro cuja thread ainda não terminou), `mutexRegistro` (protege tudo), `cvImpressoraLivre` (onde o
Escalonador dorme), `proximoIdWorker`, `proximoIdImpressora` e `encerrando`.

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `adicionarImpressora` | cria, inicia a thread, registra e `notify`. Com `idWorker = 0`, usa o primeiro worker ou cria um (tudo com a trava, então não duplica) | PrintFlow (interface/testes) |
| `removerImpressora(id, graciosa)` | com trava: tira do worker, põe em `saindo` e pede encerramento · **sem trava**: `join` (`esperarSaida`) · tira de `saindo` | PrintFlow |
| `adicionarWorker` / `removerWorker` | idem para um worker inteiro | PrintFlow |
| `falharImpressora` / `repararImpressora` | atolamento simulado / conserto | PrintFlow |
| `simularFalhaDoWorker` / `recuperarWorker` | o worker para/volta a responder (também alcança as impressoras dele que estão em `saindo`) | PrintFlow |
| `aguardarImpressorasLivres()` | dorme em `cvImpressoraLivre` até haver impressora livre ou o encerramento; **devolve a trava fechada junto com a lista** | Escalonador |
| `coletarHeartbeats()` | cada worker sem falha "manda" heartbeat; devolve id, estado e atraso de todos | VerificadorDeSaude |
| `mudarEstadoDoWorker` | aplica a mudança e as consequências (OFFLINE interrompe, RECOVERING → ONLINE repara) | VerificadorDeSaude |
| `avisarQueImpressoraFicouLivre()` | trava e `notify` (evita aviso perdido) | thread da Impressora (pela função recebida) |
| `encerrar()` | com trava: liga `encerrando`, pede ENCERRAMENTO a todas (registradas e em `saindo`) e acorda o Escalonador · sem trava: join de todas | PrintFlow, destrutor |

**7. Dependem dela:** Escalonador, VerificadorDeSaude, PrintFlow.

**8. Se fosse removida:** não haveria como adicionar/remover impressoras com segurança; o requisito 3 da
especificação cairia.

**9. Se alterar:**
* fazer o `join` **dentro** da trava em `removerImpressora` → **risco de deadlock**: se a thread da
  impressora estiver avisando que ficou livre, ela precisa do `mutexRegistro`, que o gerenciador segura
  enquanto espera por ela. E, numa remoção graciosa, o sistema inteiro para até o trabalho atual acabar
  (o escalonador não consegue a trava);
* esquecer as impressoras de `saindo` em `encerrar()` → o encerramento retornaria com a thread de uma
  impressora em remoção graciosa ainda imprimindo (cenário 19);
* tirar o `lock_guard` de `avisarQueImpressoraFicouLivre` → raramente o escalonador perde o aviso e
  dorme com impressora livre (bug intermitente: o "aviso perdido").

**10. Conceitos:** ciclo de vida de threads, exclusão mútua, variável de condição (monitor), prevenção de
deadlock, interrupção.

---

## VerificadorDeSaude — `src/nucleo/VerificadorDeSaude.hpp/.cpp`

**1. Responsabilidade:** simular e avaliar o **heartbeat** dos workers e decidir o estado de cada um.

**2-3. Atributos:** `config` (intervalos e limites), `relogio`, `gerenciador`, `mutex`/`cv`/`parar`
(dormir de forma interrompível), `heartbeatsSeguidos` (só esta thread usa), `thread`.

**4-6. Métodos**

| Método | O que faz | Quem chama |
|---|---|---|
| `executar()` | a cada `intervaloHeartbeat`, chama `verificarUmaVez` | a própria thread |
| `verificarUmaVez()` | coleta os heartbeats e pede ao gerenciador cada mudança de estado | `executar` |
| `proximoEstado(worker)` | a máquina de estados: ONLINE/DEGRADED pelo atraso; OFFLINE → RECOVERING → ONLINE depois de N heartbeats seguidos | `verificarUmaVez` |
| `iniciar()` / `encerrar()` | cria / para e faz join | PrintFlow |

**7. Dependem dela:** PrintFlow.

**8. Se fosse removida:** workers nunca mudariam de estado: um worker "caído" seguraria seus trabalhos para
sempre (as páginas não seriam confirmadas e ninguém os devolveria à fila).

**9. Se alterar:** se declarar OFFLINE no **primeiro** atraso (sem o estado DEGRADED e sem timeout), uma
lentidão momentânea já interromperia trabalhos à toa (falso positivo) e encheria a DLQ.

**10. Conceitos:** detecção de falhas por timeout, máquina de estados, thread periódica (como um *timer*).

---

## PrintFlow — `src/nucleo/PrintFlow.hpp/.cpp`

**1. Responsabilidade:** montar os componentes na ordem certa, iniciar as threads e **encerrar tudo sem
deixar thread presa**. É a única classe que a interface e os testes usam.

**2-3. Atributos:** `config` (cópia), `relogioSimulado`, `monitor`, `spooler`, `gerenciador`,
`escalonador`, `verificador` (**a ordem de declaração é a ordem de construção**), `processos` +
`mutexProcessos`, `iniciado` e `encerrado` (com `mutexCicloDeVida`) e a thread opcional de exportação.

**4-6. Métodos:** o construtor lança `std::invalid_argument` se a configuração for inválida. `iniciar()`
lança uma exceção se o log ou o Prometheus não puder ser gravado. `encerrar()` segura `mutexCicloDeVida`
do começo ao fim, então uma segunda chamada simultânea espera a primeira terminar. A ordem é: processos
(cancelar) → spooler → join dos processos → verificador → impressoras (`gerenciador.encerrar()`) →
escalonador → exportação (a última exportação acontece aqui). Também: `criarProcesso` (devolve 0 se
recusar), os repasses de uma linha para o gerenciador e o spooler, `foto()`, `textoPrometheus()` e
`exportarPrometheus()`. Chamados pela `InterfaceTerminal`, pela GUI e pelos cenários.

**7. Dependem dela:** InterfaceTerminal, GUI, cenários, main.

**8. Se fosse removida:** a interface teria de conhecer todos os componentes e a ordem de encerramento
(mais acoplamento, mais chance de erro).

**9. Se alterar:** fazer o join do escalonador **antes** de `gerenciador.encerrar()` pode travar o
programa: se a fila tem trabalho e não há impressora livre, o escalonador dorme em `cvImpressoraLivre`, e
só o encerramento do gerenciador o acorda. Esquecer `spooler.encerrar()` deixa produtores esperando
vaga até o limite de espera, e o `join` dos processos demora tudo isso.

**10. Conceitos:** criação e término de threads (FORK/JOIN), ordem de liberação de recursos.

---

## Monitoramento — `src/monitoramento/Monitoramento.hpp/.cpp`

**1. Responsabilidade:** **observar**: registrar eventos (log) e contadores. Nunca controla a impressão.

**2-3. Atributos:** `eventos` (histórico limitado, em anel), `contagens` (um contador por tipo de evento),
`mutex`, `arquivoDeLog`, `ouvinte` (Observer), `ativo` e `paginasImpressas` (atômicos).

**4-6. Métodos:** `registrar(tipo, origem, mensagem)` (todos chamam), `contarPaginaImpressa()` (impressoras),
`todasAsContagens`, `eventosRecentes` (painel/métricas), `eventosDesde` (GUI), `definirAtivo`,
`definirOuvinte` e `abrirArquivoDeLog` (interface/PrintFlow).

**7. Dependem dela:** todos os componentes (registram eventos). Ela não depende de ninguém.

**8. Se fosse removida:** o sistema imprimiria igual, mas sem log, contadores ou painel. Teste prático:
`monitoramento off`.

**9. Se alterar:** se o ouvinte chamar `registrar()` de volta → **auto-deadlock** (o mutex do Monitoramento
não é recursivo). Se `registrar` passar a chamar o Spooler, ele deixaria de ser "folha" na ordem das travas.

**10. Conceitos:** exclusão mútua, operação atômica, observabilidade (log × métrica).

---

## Apoio

### Relogio — `src/nucleo/Relogio.hpp`
Tempo simulado = tempo real decorrido ÷ `msReaisPorSegundoSimulado`. Métodos: `agora()`,
`paraDuracaoReal()`, `instanteReal()`, `dormir()`. Usado por todos que medem tempo. Os campos são
constantes, então várias threads usam sem trava. **Se removido:** voltaríamos a misturar tempo real e
simulado. **Conceito:** relógio/temporizador (o *timer* do hardware, por analogia).

### Configuracao — `src/nucleo/Configuracao.hpp`
Todos os parâmetros (capacidade, limites, heartbeat, relógio). Ninguém altera depois do início, por isso
não precisa de trava. **Se alterar** um valor padrão, muda o comportamento do modo interativo (os testes
usam a sua própria configuração).

### Validacao — `src/nucleo/Validacao.hpp` (e `src/interface/LeituraDeNumeros.hpp`)
`Validacao` tem os limites e as regras das entradas (funções **puras** que devolvem "" ou a mensagem de
erro). O núcleo, a CLI e a GUI usam as mesmas. `LeituraDeNumeros` tem uma só função, `lerNumero`, que
converte o texto digitado sem aceitar `1.5` como inteiro, `10abc`, `nan` ou `inf`. A tabela de limites está no doc 06. **Se removida:** cada
interface teria as suas próprias regras, e um `NaN` poderia chegar ao relógio (comportamento indefinido).

### Relatorio — `src/monitoramento/Relatorio.hpp`
`calcularResumo(concluidos)`: espera média, retorno médio, tempo total. Função **pura**, usada pelo painel,
pelas métricas e pelos testes. **Conceito:** métricas de escalonamento (turnaround).

### Metricas — `src/monitoramento/Metricas.hpp/.cpp`
`FotoSistema` (cópia de tudo), `calcularMetricas` (contadores vêm dos eventos; medidores vêm do estado
atual) e `gerarTextoPrometheus` (formato de exposição do Prometheus). Chamadas por `PrintFlow` e `Painel`.

### SimulacaoDeterministica — `src/simulacao/SimulacaoDeterministica.hpp/.cpp`
`simularDeterministico(entradas, impressoras, politica)`: simulação de **eventos discretos**, sem threads. O
relógio salta de evento em evento e usa as **mesmas** regras do Escalonador. Prova os números da especificação
com exatidão (cenário 15). **Se alguém mudar a regra do Escalonador, este teste percebe.**

### InterfaceTerminal e Painel — `src/interface/`
`InterfaceTerminal` lê comandos e chama `PrintFlow`. `Painel` só desenha (cores, tabelas, barras). Nenhum
dos dois mexe em fila, semáforo ou thread. **Se removidos:** o sistema funcionaria igual (os testes provam
isso, porque usam o `PrintFlow` sem a interface).

### Cenários — `src/testes/`
24 cenários com verificações ✔/✘, cada um com objetos novos (um `PrintFlow` inteiro ou só um `Spooler`
isolado). `CenariosBasicos.cpp` tem os 16 do roteiro, `CenariosDeRobustez.cpp` os de concorrência e
validação, `Ferramentas` o que eles têm em comum e `Cenarios.cpp` o catálogo e a execução. Ver doc 08.
`cenarios::catalogo()` devolve a lista (número, título, conceitos) usada pela página Testes da GUI.

### Demonstracao — `src/interface/Demonstracao.hpp`
`montarDemonstracao(PrintFlow&)`: o cenário "demo" (worker-2, 3 impressoras, 3 processos). Usado pelo
comando `demo` da CLI e pelo botão Demo da GUI, para as duas montarem exatamente a mesma coisa.

### Classes da interface gráfica — `src/gui/`
Estão descritas no [doc 14](14_interface_grafica.md) (ponte Coletor/Executor, páginas, componentes).
Funções do núcleo acrescentadas para ela: `Monitoramento::eventosDesde`, `categoriaDoEvento`,
`Metricas::saude` (a regra OPERANDO/DEGRADADO/OFFLINE saiu do Painel) e o campo
`TrabalhoImpressao::entrouNaDLQEm`.
