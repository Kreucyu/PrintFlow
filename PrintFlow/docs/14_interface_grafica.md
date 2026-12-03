# 14 · Interface gráfica (Qt 6 Widgets)

A GUI é uma **nova camada de apresentação** sobre o mesmo núcleo. Ela não reimplementa nada: lê fotos
reais do `PrintFlow` e envia comandos para a API pública que a CLI já usava. A CLI continua existindo e
compilando do mesmo jeito.

## 1. Compilar e executar

**Uma vez por máquina** (para compilar a GUI):
```bat
winget install MSYS2.MSYS2
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja"
```

**Compilar:** `compilar_gui.bat`. Ele gera `build-gui\`, com `printflow_gui.exe` (GUI), `printflow.exe`
(CLI) e todas as DLLs necessárias.

**Executar:** `build-gui\printflow_gui.exe`. A pasta `build-gui` inteira pode ser copiada para outro
computador com Windows e roda **sem instalar nada** (as DLLs do Qt e do GCC já estão lá).

**Autoteste (sem janela visível):** `build-gui\printflow_gui.exe --autoteste` (gera `autoteste_gui.txt`).
Com `--capturas <pasta>` ele também salva 13 PNGs: o Dashboard ainda sem trabalhos, as 8 páginas, o
Dashboard com os gráficos extras abertos e Dashboard, Spool e Impressoras com a janela em 1100×680.

A CLI sozinha continua compilando com `compilar.bat` (WinLibs, sem Qt), exatamente como antes.

## 2. Por que Qt 6 Widgets

| Critério | Qt 6 Widgets |
|---|---|
| Integração com C++20 | é C++ puro; usa a mesma biblioteca `printflow_nucleo` da CLI |
| Comunicação entre threads | **sinais e slots "queued"** = troca de mensagens entre threads (conceito da disciplina) |
| Tabelas, filtros e layout responsivo | prontos (`QTableView`, `QSortFilterProxyModel`, layouts) |
| Tema escuro | folha de estilo (QSS), em `Tema.cpp` |
| Dependências | só o módulo **Qt Widgets**; os gráficos são desenhados à mão com `QPainter` (sem Qt Charts) |
| Instalação no Windows | MSYS2: compilador e Qt vêm da mesma origem (sem incompatibilidade de ABI) |

Alternativas avaliadas: Dear ImGui (visual de ferramenta de desenvolvedor, tabelas mais trabalhosas),
Qt Quick/QML (exigiria um segundo idioma), wxWidgets (tema escuro fraco no Windows) e página web local
(exigiria servidor HTTP).

## 3. Arquitetura: três threads a mais, cada uma com um papel

```
 Thread da GUI (Qt)              Thread Coletor                 Thread Executor               Núcleo (inalterado)
 ──────────────────              ──────────────                 ───────────────               ───────────────────
 JanelaPrincipal + 8 páginas     a cada 250 ms:                 fila de comandos (FIFO):      PrintFlow: Spooler,
 NUNCA chama o núcleo  <──sinal── foto() + calcularMetricas()    remover, falhar, carga,  ───> Escalonador,
   recebe só cópias              + eventosDesde()               nova simulação, encerrar...   Impressoras, Workers...
 botões ──────── mensagem (comando) ──────────────────────────> resultado ──sinal──> GUI
```

| Thread | Classe | O que faz | Onde dorme |
|---|---|---|---|
| GUI | `JanelaPrincipal`, páginas | desenha e aceita cliques; **nunca** trava um mutex do núcleo | laço de eventos do Qt |
| Coletor | `Coletor` | **só lê**: tira a foto, calcula métricas, pega eventos novos e empacota | `QTimer` (laço de eventos) |
| Executor | `Executor` | **só escreve**: executa um comando por vez, na ordem; cria/encerra/troca a simulação | laço de eventos (fila de comandos) |

Por que separar leitura e escrita em threads diferentes? Alguns comandos **bloqueiam**: a remoção graciosa
espera o trabalho atual terminar, e `encerrar()`/`removerWorker` fazem `join`. Quem espera é o Executor.
A tela continua respondendo e o Coletor continua mandando fotos durante o comando (medido: ver §8).

## 4. Como a GUI conversa com o núcleo

**Leitura: `PacoteDeEstado`** (em `TiposDaPonte.hpp`). Contém a `FotoSistema` (cópias), as `Metricas`
(da **mesma** `calcularMetricas` da CLI), os eventos novos e o número da simulação. É entregue como
`shared_ptr<const PacoteDeEstado>`: **imutável**, então ler em outra thread é seguro sem trava.

**Escrita: `AcaoDeComando`** = uma função `ResultadoComando(PrintFlow&)` que roda na thread do Executor.
Cada botão vira um comando que chama a API pública do núcleo. Exemplo real (`PaginaImpressoras::remover`):

```cpp
pedir("Remover impressora #3 (graciosa)", [id, graciosa](PrintFlow& sistema) {
    return sistema.removerImpressora(id, graciosa) ? ResultadoComando::sucesso(...)
                                                    : ResultadoComando::falha("impressora #3 não encontrada");
});
```

Regra: a função só captura **valores** (ids, números, textos), nunca ponteiros para widgets ou objetos do
núcleo. Se a impressora já tiver sido removida, o núcleo só responde "não encontrada". Não existe
referência pendurada.

**A ligação:** `QMetaObject::invokeMethod(executor, ..., Qt::QueuedConnection)` coloca o pedido na
**fila de eventos** da thread do Executor e volta na hora. É o "Send" da troca de mensagens; o laço de
eventos da thread é o "Receive".

## 5. Segurança entre threads e ciclo de vida

1. **A GUI nunca chama o núcleo nem trava mutex dele.** Ela só posta mensagens e recebe pacotes prontos.
2. **A simulação é compartilhada só entre Coletor e Executor** (`shared_ptr<Simulacao>`). A GUI guarda no
   máximo `weak_ptr` (usado só pelo autoteste para provar que a simulação antiga foi destruída).
3. **Quem encerra é sempre o Executor, ANTES de soltar a referência.** Assim, a destruição do `PrintFlow`
   (na thread que soltar a última referência) nunca precisa esperar thread nenhuma.
4. **Troca de simulação:** o Executor primeiro **cria e inicia** a nova simulação. Se a configuração for
   inválida (o construtor lança uma exceção) ou o log não puder ser aberto (`iniciar()` lança uma exceção),
   o pedido é recusado com o motivo e a simulação atual **continua**. Se der certo, ele encerra a antiga
   (`encerrar()`, com todos os joins), monta a nova e avisa o Coletor por mensagem. O Coletor solta a antiga
   e a destruição é imediata. Por um instante as duas existem, mas a nova ainda não tem impressoras nem
   processos.
5. **Backpressure entre Coletor e GUI** (`guiOcupada`, atômico): se a GUI ainda está desenhando o pacote
   anterior, o Coletor não manda outro e só acumula os eventos novos. A fila de mensagens da GUI nunca
   cresce sem limite. Eventos **podem** ser descartados, mas, enquanto a simulação é observada, sempre são
   contados, e por quem descartou:
   * **pelo núcleo** (`eventosPerdidos`): o histórico em memória encheu antes da coleta (padrão: 500);
   * **pela GUI** (`eventosDescartados`): o Coletor passou de 5.000 eventos acumulados, ou o `Historico`
     passou de 5.000 guardados.

   Exceção: ao trocar de simulação, o histórico é zerado, e os eventos da antiga que ainda não tinham
   chegado à tela são descartados com ela, sem contagem.
6. **Comandos em ordem:** o Executor é uma fila FIFO. A rajada de 40 comandos do autoteste terminou
   exatamente na ordem pedida.
7. **Fechar a janela:** o `closeEvent` **adia** o fechamento e mostra "Encerrando...". A ponte manda
   `finalizar` para o FIM da fila do Executor (os comandos já pedidos terminam antes). O Executor encerra o
   núcleo, o Coletor para, as duas `QThread` fazem `quit()+wait()` e só então a janela fecha.

## 6. O que mudou no núcleo (mínimo necessário)

| Mudança | Onde | Por quê |
|---|---|---|
| `eventosDesde(sequencia)` | `Monitoramento` | a GUI busca só os eventos novos e percebe quando há lacunas |
| `categoriaDoEvento(tipo)` | `Monitoramento` | filtros por categoria (mesma classificação para CLI e GUI) |
| `SaudeGeral` em `Metricas` | `Metricas` (a regra saiu do `Painel` da CLI) | uma única regra OPERANDO/DEGRADADO/OFFLINE |
| campo `entrouNaDLQEm` | `TrabalhoImpressao` + 1 linha em `Spooler::devolverTrabalho` | horário de entrada na DLQ |
| `cenarios::catalogo()` | `Cenarios` | a página Testes lista os cenários |
| `montarDemonstracao()` | `interface/Demonstracao.hpp` | o botão Demo e o comando `demo` montam o mesmo cenário |

Para **criar a GUI**, não houve nenhuma mudança em semáforos, mutexes, threads, escalonamento ou falhas. As
correções de confiabilidade feitas depois (encerramento, validação das entradas, log e Prometheus) estão nos
docs 02, 05 e 06.
**Pausa/retomada e mudança de velocidade com a simulação rodando NÃO foram implementadas** (decisão
"opção B"). A velocidade do relógio é escolhida em "Nova simulação".

## 7. Classes novas (`src/gui/`)

| Classe | Responsabilidade |
|---|---|
| `TiposDaPonte` | `Simulacao`, `PacoteDeEstado`, `ResultadoComando`, `AcaoDeComando` e as regras de ciclo de vida |
| `Coletor` | thread que lê o núcleo e entrega pacotes (com backpressure) |
| `Executor` | thread que executa comandos em ordem; dono da simulação |
| `PonteNucleo` | único ponto de contato GUI ↔ núcleo; cria as threads; coordena o encerramento |
| `Historico` | amostras dos pacotes para os gráficos ao longo do tempo (não calcula métricas) |
| `Tema` | cores por estado, folha de estilo escura e os três tipos de botão (primário, normal e perigo) |
| `JanelaPrincipal` | navegação, barra superior, indicador "Executando...", status, fechamento seguro |
| `componentes/` | `CartaoMetrica`, `ListaDeNumeros`, `GraficoLinha/Barras/Rosca` (QPainter), `FaixaDaFila`, `Tabela`, `PainelDetalhes` |
| `paginas/` | Dashboard, Impressoras, Workers, Spool, Trabalhos, DLQ, Eventos, Testes |
| `dialogos/` | formulários: nova impressora/worker/processo, carga, nova simulação, confirmação |
| `Autoteste` | testes automáticos da ponte e da janela + capturas de tela |

**Tamanho (linhas de código, sem linhas em branco):** ponte 336 · janela/tema/histórico 707 · componentes
881 · páginas e diálogos 1.752 · autoteste 753. São **~4.400** no total. **Para a apresentação, o
essencial é a ponte (~340 linhas)**: é ali que estão as threads, a troca de mensagens e o ciclo de vida.
O resto é desenho de tela.

## 8. Páginas e o que cada uma usa do núcleo

| Página | Mostra | Ações (método do núcleo) |
|---|---|---|
| Dashboard | saúde, 4 indicadores, fila e concluídos ao longo do tempo, "Outros números"; throughput, estados (rosca) e utilização por impressora em "Mostrar mais gráficos" | — |
| Impressoras | tabela, detalhes, utilização no tempo, eventos da impressora | adicionar, remover, remover graciosa, simular falha, reparar |
| Workers | estado, heartbeat, capacidade, impressoras, histórico de quedas/recuperações (dos eventos) | adicionar, remover, simular falha, recuperar |
| Spool | fila na ordem do núcleo (sem reordenar), faixa FIFO, ocupação do semáforo `vagas` | — (só observa) |
| Trabalhos | todos os trabalhos (sem repetir), filtro, busca, detalhes; processos | novo processo, gerar carga (`criarProcesso`) |
| DLQ | motivo, tentativas, horário, páginas preservadas, eventos | reenviar (`reenviarDaDLQ`) |
| Eventos | log ao vivo, filtros por categoria, busca, eventos descartados | — |
| Testes | os 24 cenários da CLI, saída ao vivo | executa `printflow.exe --cenario N` em **outro processo** (`QProcess`) |

Barra superior: **Demo**, **Nova simulação...** (com configuração e velocidade do relógio) e **Encerrar
simulação**. Abaixo do menu lateral fica a saúde atual, visível em qualquer página.

**Organização visual.** O Dashboard segue esta ordem, de cima para baixo:
1. **Saúde do sistema:** o estado (OPERANDO, DEGRADADO, OFFLINE ou ENCERRADA) e uma frase com o motivo. Em
   DEGRADADO, a frase diz quantos workers estão fora de ONLINE, quantas impressoras têm falha e quantos
   trabalhos estão na DLQ.
2. **Quatro indicadores:** ocupação do spool, concluídos, throughput e espera média.
3. **Dois gráficos:** fila e trabalhos pendentes, e trabalhos concluídos. Enquanto não chega nenhum
   trabalho, um aviso de uma linha ocupa o lugar deles.
4. **Outros números:** recebidos, rejeitados, na DLQ, retorno médio, pico da fila, páginas impressas,
   utilização média, workers e impressoras.
5. **"Mostrar mais gráficos":** abre throughput, estados (rosca) e utilização por impressora.

Regras visuais comuns a todas as páginas:
* **Cores:** números e textos são neutros. A cor forte fica para os botões principais, a seleção e o
  que pede atenção. A ocupação do spool fica amarela a partir de 70% e vermelha a partir de 90%.
  Rejeitados, devolvidos e páginas que faltam ficam laranja. DLQ, falha e OFFLINE ficam vermelhos. Nas
  tabelas, cada estado mantém a sua cor, mas sem negrito.
* **Botões:** o primário é azul e preenchido, o normal é cinza escuro com borda, e o destrutivo tem fundo
  transparente com borda e texto vermelhos. As confirmações continuam as mesmas.
* **Painel de detalhes** (Impressoras, Workers, DLQ): aparece só quando há uma linha selecionada e rola
  quando o conteúdo não cabe.
* **Sem ícones, animações, gradientes ou sombras.**

## 9. Limitações (ditas com honestidade)

* **Sem pausa/retomada** e sem mudar a velocidade durante a simulação (opção B).
* **Foto por partes:** num pacote isolado, um trabalho "em trânsito" (acabando de sair de uma impressora)
  pode não aparecer por 250 ms. A tabela de Trabalhos junta os 4 lugares sem repetir. O autoteste espera o
  estado final em vez de olhar um pacote só.
* **Históricos limitados:** o núcleo guarda os últimos 500 eventos; a GUI guarda até 5.000 e ~3 min de
  amostras. A página Eventos mostra **separadamente** quantos foram descartados pelo núcleo e pela GUI.
* **"Interromper impressora sem contar falha"** não existe no núcleo. A GUI oferece "Simular falha" e
  "Remover".
* **Página Testes** precisa do `printflow.exe` na mesma pasta da GUI (o `compilar_gui.bat` já faz isso).
* **Tabelas largas em janelas estreitas:** em cada tabela, uma coluna de texto (Arquivo, Trabalho atual,
  Motivo, Mensagem...) ocupa o espaço que sobra. Quando a janela fica menor que a soma das colunas, essa coluna volta
  à largura configurada e aparece uma barra de rolagem horizontal, em vez de cortar o texto. Isso ainda
  acontece em Impressoras com os detalhes abertos e em Trabalhos com a janela no tamanho mínimo.
* **Verificação visual:** o autoteste confere dados, ordem, responsividade e encerramento, e as capturas foram
  conferidas. **Uso com mouse e teclado** (diálogos, cliques) não é coberto por teste automático. A exceção é
  a leitura dos pedidos do diálogo "Novo processo" (`dialogos::lerPedidos`), testada sem abrir a janela.

## 10. Validação executada

**Versão atual:** autoteste com **86/86** verificações em 5 execuções e **99/99** com as 13
capturas, conferidas visualmente. A validação completa está no [doc 08](08_testes.md).

**Primeira versão da GUI** (resultados da época):

| Teste | Resultado |
|---|---|
| Autoteste da ponte + janela | **66/66** em 3 rodadas seguidas (~10 s cada), sem avisos do Qt |
| Autoteste com capturas | **74/74**; 8 capturas conferidas visualmente |
| Comando demorado (remoção graciosa ~1,25 s) | GUI travou no máximo **8 ms**; 5 fotos chegaram durante o comando |
| Rajada de 40 comandos | executados na ordem exata |
| Troca de simulação ocupada / finalização | simulações antigas destruídas (`weak_ptr` expirado); finalização em ~8 ms |
| Janela real (plataforma Windows) | abriu, respondeu e **fechou pelo X em 76 ms**, código de saída 0 |
| Cenários da CLI | 16/16 no build WinLibs e 16/16 no build MSYS2 |

## 11. "Se eu modificar isso, o que acontece?" (GUI)

* **Chamar `sistema.removerImpressora(...)` direto num botão (na thread da GUI):** a janela congela
  durante a remoção graciosa ou o encerramento. Correção: sempre `pedir(...)`.
* **Guardar `shared_ptr<Simulacao>` numa página:** a simulação antiga não é destruída na troca, e a
  destruição pode acabar na thread da GUI. Correção: páginas guardam só o pacote (cópias).
* **Tirar a flag `guiOcupada`:** com a GUI lenta, os pacotes se acumulam na fila de mensagens (memória
  crescendo, telas atrasadas).
* **Soltar a simulação no Executor sem `encerrar()` antes:** a destruição passa a fazer join das threads
  na thread que soltar por último (podendo ser o Coletor), atrasando as fotos.
* **Fazer `quit()+wait()` das QThreads no `closeEvent` direto:** a GUI bloquearia esperando o Executor
  terminar um comando longo. Por isso o fechamento é adiado e encadeado por mensagens.

## 12. Perguntas prováveis sobre a GUI

**A GUI mudou alguma regra do simulador?** Não. Ela só usa a API pública do `PrintFlow`. As métricas vêm
de `calcularMetricas`, a mesma função da CLI. As únicas mudanças no núcleo estão na tabela do §6.

**Onde estão os conceitos de SO na GUI?** Threads (Coletor e Executor), troca de mensagens (sinais queued =
Send/Receive em filas de eventos), produtor-consumidor (GUI produz comandos, Executor consome em ordem),
backpressure (`guiOcupada`) e ciclo de vida/encerramento seguro (join só quando as threads estão ociosas).

**Por que a GUI não lê o núcleo direto, já que `foto()` é rápida?** Porque assim a thread da GUI nunca
participa da ordem de travas do núcleo. Se algum dia o núcleo segurar uma trava por mais tempo, a tela não
congela.

**O que acontece se eu clicar em vários botões rápido?** Os pedidos entram na fila do Executor e são
atendidos em ordem. O indicador mostra "Executando: ... (+N na fila)".

**E se eu fechar a janela no meio de uma remoção graciosa?** O fechamento entra no fim da fila: a remoção
termina, o núcleo é encerrado na ordem segura, as threads terminam e a janela fecha.
