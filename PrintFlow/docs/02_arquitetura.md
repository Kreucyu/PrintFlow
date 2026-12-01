# 02 · Arquitetura

## 1. Visão geral

```
                          ┌─────────────────────── PrintFlow (o "Core") ───────────────────────┐
                          │                                                                     │
 Processo P1 ─┐           │   ┌───────────────┐   DOWN(trabalhosProntos)   ┌──────────────┐     │
 Processo P2 ─┼─enviar──> │   │    Spooler    │ ─────────────────────────> │  Escalonador │     │
 Processo P3 ─┘ Trabalho  │   │  fila única   │ <── retirarProximoTrabalho │  (1 thread)  │     │
 (threads produtoras)     │   │  vagas/prontos│                            └──────┬───────┘     │
                          │   └───────▲───────┘                                   │ atribuir    │
                          │           │ concluir / devolver                       ▼             │
                          │           │                      ┌───── GerenciadorImpressoras ───┐ │
                          │           │                      │  worker-1 (ONLINE)             │ │
                          │           └──────────────────────│    Impressora A  (thread)      │ │
                          │                                  │    Impressora B  (thread)      │ │
                          │                                  │  worker-2 (OFFLINE)            │ │
                          │                                  │    Impressora C  (thread)      │ │
                          │                                  └──────────────▲─────────────────┘ │
                          │                     mudarEstadoDoWorker          │                  │
                          │                    ┌─────────────────────────────┘                  │
                          │                    │  VerificadorDeSaude (1 thread, heartbeat)       │
                          └────────────────────┴─────────────────────────────────────────────────┘
       todos os componentes ──registrar(evento)──> Monitoramento ──> Painel (terminal) / Prometheus
```

Leitura em uma frase: **os processos só conhecem o Spooler; o Escalonador tira trabalhos do Spooler e
os entrega às impressoras; as impressoras devolvem o resultado ao Spooler; o Monitoramento observa tudo.**

## 2. Componentes e responsabilidades

| Componente | Responsabilidade (uma só) | Tem thread? |
|---|---|---|
| `TrabalhoImpressao` | dados de um pedido (analogia com o PCB) | não |
| `Processo` | cliente que entrega trabalhos ao spool (produtor) | **sim** (1 por processo) |
| `Spooler` | guardar a fila única e sincronizar produtores e consumidor | não (é usado por várias) |
| `Escalonador` | decidir qual trabalho sai e para qual impressora vai | **sim** (1) |
| `Impressora` | "imprimir" página por página e aceitar interrupções | **sim** (1 por impressora) |
| `Worker` | agrupar impressoras e ter um estado de saúde | não (só dados) |
| `GerenciadorImpressoras` | registro de workers/impressoras; entrada, saída e falhas | não |
| `VerificadorDeSaude` | heartbeat: decidir ONLINE/DEGRADED/OFFLINE/RECOVERING | **sim** (1) |
| `PrintFlow` | montar, iniciar e encerrar tudo na ordem certa | opcional (exportação Prometheus) |
| `Monitoramento` | registrar eventos e contadores (só observa) | não |
| `Metricas` / `Relatorio` | transformar fotos do sistema em números | não |
| `Relogio` / `Configuracao` | tempo simulado / parâmetros | não |
| `Validacao` | regras e limites das entradas, iguais na CLI, na GUI e no núcleo | não |
| `SimulacaoDeterministica` | validar regras e fórmulas sem threads | não |
| `InterfaceTerminal` / `Painel` | comandos e desenho no terminal | é a thread principal |
| `Cenarios` | testes reproduzíveis | usa a thread principal |

## 3. Mapa de threads

| Thread | Quantas | Onde está o código | Onde ela dorme (sem gastar CPU) |
|---|---|---|---|
| principal (terminal ou testes) | 1 | `main.cpp`, `InterfaceTerminal::executar` | lendo o teclado |
| Processo | 1 por processo | `Processo::executar` | `cv.wait_for` entre envios; semáforo `vagas` se o spool estiver cheio |
| Escalonador | 1 | `Escalonador::despacharUmTrabalho` | semáforo `trabalhosProntos`; `cvImpressoraLivre` |
| Impressora | 1 por impressora | `Impressora::executar` | `cv.wait` (sem trabalho); `cv.wait_until` (durante cada página) |
| VerificadorDeSaude | 1 | `VerificadorDeSaude::executar` | `cv.wait_for` (intervalo do heartbeat) |
| Exportação Prometheus | 0 ou 1 | `PrintFlow::executarExportacao` | `cv.wait_for` (intervalo de exportação) |

## 4. Mapa de dependências (reflete os `#include` e as chamadas reais)

Seta `A ──> B` significa "A chama métodos de B".

```
InterfaceTerminal ──> PrintFlow ──> (cria e liga todos abaixo)
       │                 │
       └──> Painel       ├──> Processo ────────────────┐
                         │                             ▼
                         ├──> Escalonador ──────────> Spooler ──────────> Monitoramento
                         │        │                     ▲   ▲                  ▲
                         │        └──> GerenciadorImpressoras  │               │
                         │                 │   ▲        │      │               │
                         │                 │   │ (aviso "fiquei livre": função recebida no construtor)
                         │                 ▼   │        │      │
                         │              Worker ──> Impressora ─┘ (concluir / devolver)
                         │                 ▲
                         └──> VerificadorDeSaude (lê e muda estado de workers via Gerenciador)

Cenarios ──> PrintFlow, SimulacaoDeterministica, Painel
SimulacaoDeterministica ──> Escalonador::escolherTrabalho / escolherImpressora (funções estáticas), Relatorio
Metricas ──> Relatorio (calcularResumo)
Todos usam: Relogio, Configuracao, Formatacao (utilitários sem estado mutável)
```

Pontos importantes do mapa:

* **Processo não conhece Impressora** (cliente-servidor: só fala com o Spooler).
* **Spooler não conhece Escalonador nem Impressora como objetos.** Ele só usa a *função de regra*
  `Escalonador::escolherTrabalho` dentro de `retirarProximoTrabalho`.
* **Impressora não conhece o GerenciadorImpressoras**: recebe no construtor uma função
  `avisarQueFicouLivre` (baixo acoplamento, sem dependência circular).
* **Monitoramento não depende de ninguém.** Por isso ele pode ser desligado sem quebrar a impressão.

## 5. Ordem das travas (prevenção de deadlock)

```
Nível 1:  GerenciadorImpressoras::mutexRegistro
Nível 2:  Impressora::mutex (de cada impressora)   |   Spooler::mutexFila
Nível 3:  Monitoramento::mutex  (folha: nunca chama ninguém)
Nível 4:  painel::mutexSaida    (só escreve no terminal)
```

Regra: uma thread só pode pegar uma trava de nível **maior** do que as que já segura. A espera circular,
uma das 4 condições de deadlock, fica impossível. Detalhes no doc 05.

As travas do próprio `PrintFlow` (`mutexCicloDeVida`, depois `mutexArquivoExportado`, depois
`mutexProcessos`) vêm **antes** do nível 1: só quem chama a API as pega, e as threads das impressoras, do
escalonador e dos processos nunca precisam delas.

### Encerramento

`PrintFlow::encerrar()` para quem produz, depois quem despacha e por último quem imprime (passo a passo no
doc 04). Quando ele retorna:

* **nenhuma thread do sistema está viva**, nem as de impressoras que estavam sendo removidas naquele
  momento. Remoções imediatas terminam. Remoções **graciosas** são interrompidas, e o trabalho volta à fila
  com o progresso e sem contar falha;
* **nada novo entrou na fila depois do corte** (o instante em que o Spooler passa a recusar envios e
  reenvios da DLQ). As devoluções das impressoras continuam entrando;
* o semáforo `vagas` vale exatamente **capacidade − ocupação** (a explicação está no doc 05);
* **todas** as chamadas a `encerrar()`, mesmo simultâneas, só retornam depois que ele terminou.

Contrato: `encerrar()` não pode ser chamado por uma thread do próprio sistema nem pelo ouvinte de eventos
(ela esperaria por si mesma). O objeto `PrintFlow` não pode ser destruído enquanto outra thread ainda
estiver dentro de um método dele.

### Persistência: não existe

Fila, concluídos, DLQ e progresso ficam **só na memória** e somem quando o programa fecha. "Nada se perde no
encerramento" significa que os trabalhos continuam no objeto e aparecem no relatório final. O PrintFlow
**não** os recupera na próxima execução. Só o log e o arquivo do Prometheus ficam no disco.

## 6. Padrões de projeto (só os que simplificam)

* **Observer (forma mínima):** o `Monitoramento` aceita um "ouvinte" (`definirOuvinte`) que é avisado a
  cada evento. A interface usa isso para o log ao vivo e os testes para mostrar eventos. O Monitoramento
  não sabe nada de terminal ou cores. Não criamos interfaces abstratas porque só existe um tipo de ouvinte.
* **Strategy: não usado de propósito.** São só duas políticas (FIFO e SJF experimental), resolvidas com um
  `if` em `Escalonador::escolherTrabalho`. Com muitas políticas, aí sim valeria uma hierarquia.
* **Sem Singleton, Factory ou Decorator**: não resolveriam nenhum problema real aqui.

## 7. Inspiração em sistemas reais (e o que é só inspiração)

| Sistema real | Ideia aproveitada | O que NÃO fazemos |
|---|---|---|
| RabbitMQ | fila central, consumidores, *ack* (confirmação por página), DLQ, backpressure | rede, persistência, protocolo AMQP |
| Kubernetes / clusters | workers com heartbeat e estados de saúde | máquinas reais, rede |
| Prometheus | contadores e medidores; formato texto de exposição | servidor HTTP (exportamos para arquivo) |
| Grafana | painel com saúde, filas, utilização e eventos | (o painel é o terminal; JSON opcional em `dashboards/`) |

## 8. Duas interfaces sobre o mesmo núcleo

```
 InterfaceTerminal (CLI) ──chama direto──> PrintFlow  <──comandos/fotos── PonteNucleo ──> GUI Qt (doc 14)
                                                                         (threads Coletor e Executor)
```

O núcleo vira a biblioteca `printflow_nucleo` (CMake) e as duas interfaces a usam. A GUI acrescenta duas
threads próprias: o **Coletor** só lê fotos e o **Executor** executa comandos em ordem. Assim a thread da
tela nunca toca nos mutexes do núcleo. Detalhes no [doc 14](14_interface_grafica.md).

## 9. Por que essa arquitetura é escalável

* A fila não depende do número de impressoras nem de processos: dá para criar 50 processos (`carga 50 10`)
  ou 20 impressoras sem mudar código.
* Impressoras e workers entram e saem a qualquer momento: o escalonador sempre olha "quem está livre agora".
* A separação "decidir" (Escalonador, VerificadorDeSaude) × "executar" (Spooler, GerenciadorImpressoras)
  permitiria, no futuro, trocar a chamada de função por uma mensagem de rede sem mexer nas regras.
