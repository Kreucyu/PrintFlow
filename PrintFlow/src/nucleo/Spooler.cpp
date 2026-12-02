// =====================================================================================================
// ARQUIVO: Spooler.cpp  (implementação do Spooler)
//
// RESUMO DO PRODUTOR-CONSUMIDOR (compare com o livro / material da disciplina):
//
//   Produtor (thread do Processo)            Consumidor (thread do Escalonador)
//     DOWN(vagas)                              DOWN(trabalhosProntos)
//     lock(mutexFila)                          lock(mutexFila)
//       insere na fila                           retira da fila
//     unlock(mutexFila)                        unlock(mutexFila)
//     UP(trabalhosProntos)                     ... entrega à impressora ...
//                                              (o UP(vagas) só acontece quando o trabalho CONCLUI)
//
// Por que a vaga só volta quando o trabalho conclui (e não quando sai da fila)? Porque um trabalho que está
// imprimindo pode ser INTERROMPIDO e precisar voltar para a fila. Se a vaga dele já tivesse sido dada a outro,
// ele poderia não ter lugar para voltar. Assim, todo trabalho interrompido sempre tem a vaga garantida.
// =====================================================================================================

#include "nucleo/Spooler.hpp"

#include <algorithm>   // std::find_if, std::max, std::min (≈ métodos de Stream/LINQ)
#include <chrono>      // tempo: std::chrono::steady_clock, milliseconds...
#include <cstddef>     // std::ptrdiff_t
#include <utility>     // std::move

#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"

// [C++] "namespace { ... }" sem nome = tudo aqui dentro só é visível NESTE arquivo .cpp
//       (≈ "private static" de um arquivo; nenhum outro arquivo enxerga estas constantes).
namespace {
// [C++] "constexpr" = constante calculada na compilação (≈ "static final" / "const").
// De quanto em quanto tempo quem espera vaga confere se o sistema está encerrando.
constexpr std::chrono::milliseconds INTERVALO_DE_VERIFICACAO{50};
const std::string SISTEMA_ENCERRANDO = "o sistema está sendo encerrado";
}

// Construtor.
// [C++] O trecho depois de ":" é a "lista de inicialização": inicializa cada campo ANTES do corpo { }.
//       Equivale a escrever "this.config = config; this.vagas = new Semaphore(capacidade); ..." no
//       construtor Java/C#. Referências (&) e campos const SÓ podem ser inicializados aqui.
Spooler::Spooler(const Configuracao& config, const Relogio& relogio, Monitoramento& monitor)
    : config(config),
      relogio(relogio),
      monitor(monitor),
      // [SO: SEMÁFORO] valores iniciais: "vagas" = capacidade (spool vazio, tudo livre) ...
      vagas(config.capacidadeDoSpool),
      // ... e "trabalhosProntos" = 0 (ainda não há nenhum trabalho na fila).
      trabalhosProntos(0) {}

// -----------------------------------------------------------------------------------------------------
// enviarTrabalho: lado PRODUTOR. Roda na thread de um Processo.
// [C++] "Spooler::enviarTrabalho" = método enviarTrabalho da classe Spooler (implementado fora da classe).
// -----------------------------------------------------------------------------------------------------
std::optional<int> Spooler::enviarTrabalho(int idProcesso, const std::string& nomeProcesso,
                                           const std::string& nomeArquivo, int paginas) {
    // Trabalho sem páginas não faz sentido: devolve "nada" (≈ return Optional.empty() / null).
    if (paginas <= 0) return std::nullopt;

    // [C++] Uma LAMBDA (função anônima), ≈ "(motivo) -> { ... }" do Java ou "motivo => { ... }" do C#.
    //       "[&]" = a lambda pode usar as variáveis locais daqui (nomeProcesso, nomeArquivo) por referência.
    //       "-> std::optional<int>" = tipo de retorno da lambda.
    // Ela registra o evento de rejeição e devolve "nada".
    const auto rejeitar = [&](const std::string& motivo) -> std::optional<int> {
        monitor.registrar(TipoEvento::TRABALHO_REJEITADO, nomeProcesso,
                          "'" + nomeArquivo + "' rejeitado: " + motivo);
        return std::nullopt;
    };

    // [SO: SEMÁFORO] DOWN(vagas), PRIMEIRA tentativa, sem bloquear: try_acquire() pega uma vaga se houver
    // e devolve true; se o spool estiver cheio, devolve false na hora (≈ Semaphore.tryAcquire()).
    if (!vagas.try_acquire()) {
        // Spool cheio: avisa que o processo vai ficar esperando ([SO: BACKPRESSURE] o produtor é freado).
        monitor.registrar(TipoEvento::FILA_CHEIA, nomeProcesso,
                          "spool cheio (" + std::to_string(config.capacidadeDoSpool) +
                              " trabalhos): '" + nomeArquivo + "' aguardando vaga");
        // [SO: SEMÁFORO] DOWN(vagas) COM ESPERA: a thread do processo BLOQUEIA aqui (estado "bloqueado"
        // do diagrama de estados de processos) até abrir vaga, até o tempo limite ou até o encerramento.
        if (!esperarVaga()) {
            // Não conseguiu vaga: o trabalho é rejeitado (o processo não fica preso para sempre).
            // [C++] "a ? b : c" é o operador ternário, igual ao do Java/C#.
            return rejeitar(encerrando ? SISTEMA_ENCERRANDO
                                       : "nenhuma vaga abriu em " + segundos(config.esperaMaximaPorVaga));
        }
    }
    // Daqui para baixo a thread JÁ TEM uma vaga (fez o DOWN com sucesso).

    // [SO: MUTEX] Entra na REGIÃO CRÍTICA: trava mutexFila.
    // [C++] std::unique_lock trava o mutex no construtor e DESTRAVA SOZINHO quando a variável "trava" sai
    //       de escopo (fim da função). Isso se chama RAII. É como o "synchronized(obj) { ... }" do Java ou o
    //       "lock(obj) { ... }" do C#, que destravam ao sair do bloco. A diferença do unique_lock para o
    //       lock_guard (usado em outros métodos) é que o unique_lock deixa destravar ANTES, com unlock().
    std::unique_lock<std::mutex> trava(mutexFila);
    // [SO: ENCERRAMENTO] Confere o "corte" COM A TRAVA: se o sistema começou a encerrar, este trabalho não
    // entra. Como "encerrando" só muda com esta mesma trava, ou o trabalho entra antes do corte, ou não entra.
    if (encerrando) {
        trava.unlock();
        // [SO: SEMÁFORO] UP(vagas): devolve a vaga que pegou e não vai usar (senão ela "sumiria").
        vagas.release();
        return rejeitar(SISTEMA_ENCERRANDO);
    }

    // Monta o novo trabalho. [C++] "TrabalhoImpressao novo;" já CRIA o objeto (não precisa de "new").
    // Em C++ objetos podem viver direto na pilha (stack), como as structs do C#.
    TrabalhoImpressao novo;
    novo.id = proximoId++;               // gera o próximo id (seguro: estamos dentro da região crítica)
    novo.idProcesso = idProcesso;
    novo.nomeProcesso = nomeProcesso;
    novo.nomeArquivo = nomeArquivo;
    novo.totalPaginas = paginas;
    novo.paginasRestantes = paginas;
    novo.chegada = relogio.agora();      // instante de chegada (relógio simulado), usado no turnaround

    const int id = novo.id;
    ocupacao++;                          // mais um trabalho ocupando vaga no spool
    // [C++] std::move = "transfere" o conteúdo do objeto em vez de copiar (o "novo" fica vazio depois).
    //       É só uma otimização; em Java/C# isso não existe porque objetos são passados por referência.
    inserirNaFila(std::move(novo));
    const size_t posicao = fila.size();  // posição em que ele entrou (só para a mensagem)
    // [SO: MUTEX] Sai da região crítica o mais cedo possível (regra: nunca segurar trava sem necessidade).
    trava.unlock();

    // Registra o evento FORA da trava (o Monitoramento tem o próprio mutex; não aninhamos travas à toa).
    monitor.registrar(TipoEvento::TRABALHO_RECEBIDO, nomeDoTrabalho(id),
                      "'" + nomeArquivo + "' (" + std::to_string(paginas) + " pág) de " +
                          nomeProcesso + " entrou na fila (posição " + std::to_string(posicao) + ")");
    // [SO: SEMÁFORO] UP(trabalhosProntos): avisa o consumidor (Escalonador) que há mais um trabalho na fila.
    // Se o Escalonador estava dormindo em aguardarTrabalhoPronto(), ele acorda.
    trabalhosProntos.release();
    return id;
}

// -----------------------------------------------------------------------------------------------------
// esperarVaga: o DOWN(vagas) com espera, feito em "fatias" de 50 ms.
// Por que em fatias e não um acquire() simples? Para que, no encerramento, quem está esperando perceba e
// desista sozinho, SEM precisarmos fazer um UP "falso" no semáforo (essa permissão extra sobraria e
// estragaria a conta de vagas). Custo: quem espera leva até 50 ms para perceber o encerramento.
// Isso NÃO é busy waiting: dentro de cada fatia a thread está realmente dormindo no semáforo.
// -----------------------------------------------------------------------------------------------------
bool Spooler::esperarVaga() {
    // Instante limite = agora + espera máxima (convertida do relógio simulado para tempo real).
    // [C++] "auto" ≈ "var" do Java/C#: o compilador deduz o tipo.
    const auto limite = std::chrono::steady_clock::now() + relogio.paraDuracaoReal(config.esperaMaximaPorVaga);
    while (!encerrando && std::chrono::steady_clock::now() < limite) {
        const auto proximaVerificacao = std::chrono::steady_clock::now() + INTERVALO_DE_VERIFICACAO;
        // [SO: SEMÁFORO] Tenta o DOWN esperando NO MÁXIMO até o fim desta fatia (ou até o limite total).
        // ≈ Semaphore.tryAcquire(timeout) do Java / SemaphoreSlim.Wait(timeout) do C#.
        if (vagas.try_acquire_until(std::min(limite, proximaVerificacao))) return true;
    }
    return false;  // passou do limite ou o sistema está encerrando
}

// -----------------------------------------------------------------------------------------------------
// inserirNaFila: insere o trabalho na posição certa. SEMPRE chamado com mutexFila JÁ TRAVADO por quem chama.
// -----------------------------------------------------------------------------------------------------
void Spooler::inserirNaFila(TrabalhoImpressao trabalho) {
    // [SO: ESTADOS] O trabalho passa para o estado PRONTO (como um processo pronto esperando a CPU).
    trabalho.estado = EstadoTrabalho::PRONTO;
    trabalho.entrouNaFilaEm = relogio.agora();

    // Procura o primeiro trabalho com id MAIOR que o deste e insere antes dele. Resultado: a fila fica
    // sempre ordenada por ordem de chegada. Um trabalho novo vai para o fim; um trabalho INTERROMPIDO
    // (id antigo) volta para perto da FRENTE, respeitando a ordem em que chegou.
    // [C++] std::find_if ≈ stream().filter(...).findFirst() (Java) / FirstOrDefault (C#), mas devolve
    //       um "iterador" (uma posição na coleção) em vez do elemento.
    const auto posicao = std::find_if(fila.begin(), fila.end(), [&](const TrabalhoImpressao& outro) {
        return outro.id > trabalho.id;
    });
    fila.insert(posicao, std::move(trabalho));

    // Atualiza os picos (estatísticas). [C++] static_cast<int>(x) = conversão de tipo, ≈ (int) x.
    picoDaFila = std::max(picoDaFila, static_cast<int>(fila.size()));
    picoDeOcupacao = std::max(picoDeOcupacao, ocupacao);
}

// -----------------------------------------------------------------------------------------------------
// aguardarTrabalhoPronto: lado CONSUMIDOR. Roda na thread do Escalonador.
// -----------------------------------------------------------------------------------------------------
bool Spooler::aguardarTrabalhoPronto() {
    // [SO: SEMÁFORO] DOWN(trabalhosProntos). Se o valor for 0 (fila vazia), a thread do Escalonador
    // BLOQUEIA aqui sem gastar CPU, até alguém fazer UP (um trabalho novo, devolvido ou reenviado).
    trabalhosProntos.acquire();
    // No encerramento, encerrar() faz um UP extra só para acordar o Escalonador; aqui ele vê "encerrando"
    // e devolve false, e o laço do Escalonador termina.
    return !encerrando;
}

// -----------------------------------------------------------------------------------------------------
// retirarProximoTrabalho: tira um trabalho da fila. Roda na thread do Escalonador.
// -----------------------------------------------------------------------------------------------------
TrabalhoImpressao Spooler::retirarProximoTrabalho(PoliticaEscalonamento politica,
                                                  const std::string& nomeImpressora) {
    // [SO: MUTEX] Região crítica: REMOÇÃO da fila.
    // [C++] std::lock_guard = trava simples: trava aqui e destrava sozinho no fim do método (≈ synchronized).
    std::lock_guard<std::mutex> trava(mutexFila);
    // [SO: ESCALONAMENTO] O Escalonador decide a posição (FIFO = sempre a primeira, posição 0).
    // A fila NUNCA está vazia aqui: quem chega aqui fez DOWN(trabalhosProntos) antes, e o valor desse
    // semáforo acompanha o tamanho da fila.
    const auto escolhido = fila.begin() + static_cast<std::ptrdiff_t>(Escalonador::escolherTrabalho(fila, politica));
    // MOVE o trabalho para fora da fila e o apaga da fila. Depois disso ele não está mais na fila, então
    // duas impressoras NUNCA recebem o mesmo trabalho.
    TrabalhoImpressao trabalho = std::move(*escolhido);
    fila.erase(escolhido);

    const double agora = relogio.agora();
    // Soma o tempo que ele passou esperando na fila (pode ter entrado e saído mais de uma vez).
    trabalho.esperaAcumulada += agora - trabalho.entrouNaFilaEm;
    if (trabalho.inicio < 0) trabalho.inicio = agora;   // só a PRIMEIRA vez que começa a imprimir
    // [SO: ESTADOS] PRONTO -> IMPRIMINDO (como "pronto -> executando" de um processo, o "dispatch").
    trabalho.estado = EstadoTrabalho::IMPRIMINDO;
    trabalho.impressora = nomeImpressora;
    return trabalho;
}

// -----------------------------------------------------------------------------------------------------
// concluirTrabalho: a impressora terminou todas as páginas. Roda na thread da Impressora.
// -----------------------------------------------------------------------------------------------------
void Spooler::concluirTrabalho(TrabalhoImpressao trabalho) {
    // [SO: ESTADOS] IMPRIMINDO -> CONCLUÍDO.
    trabalho.estado = EstadoTrabalho::CONCLUIDO;
    trabalho.fim = relogio.agora();
    // Mensagem com espera e retorno (turnaround = fim - chegada).
    const std::string mensagem = "'" + trabalho.nomeArquivo + "' concluído na " + trabalho.impressora +
                                 " | espera " + segundos(trabalho.tempoDeEspera()) +
                                 " | retorno " + segundos(trabalho.tempoDeRetorno());
    // Move para a lista de concluídos e devolve a vaga (UP(vagas) acontece dentro de sairDoSpool).
    sairDoSpool(std::move(trabalho), concluidos, TipoEvento::TRABALHO_CONCLUIDO, mensagem);
}

// -----------------------------------------------------------------------------------------------------
// devolverTrabalho: o trabalho foi INTERROMPIDO no meio (impressora removida, falha, worker caiu...).
// Roda na thread da Impressora. As páginas já confirmadas NÃO são perdidas (checkpoint por página).
// -----------------------------------------------------------------------------------------------------
void Spooler::devolverTrabalho(TrabalhoImpressao trabalho, MotivoInterrupcao motivo) {
    trabalho.interrupcoes++;
    // [SO: TOLERÂNCIA A FALHAS] Só FALHAS contam para a DLQ (remoção de impressora e encerramento não contam).
    if (contaComoFalha(motivo)) {
        trabalho.falhas++;
        // Passou do limite de falhas? Vai para a DLQ em vez de voltar para a fila.
        // (limiteDeFalhas <= 0 significa "sem limite": nunca vai para a DLQ.)
        if (config.limiteDeFalhas > 0 && trabalho.falhas >= config.limiteDeFalhas) {
            enviarParaDLQ(std::move(trabalho), motivo);
            return;
        }
    }

    // Monta nome e mensagem ANTES de mover o trabalho (depois do std::move ele fica vazio).
    const std::string nome = nomeDoTrabalho(trabalho.id);
    const std::string mensagem = "voltou para a fila com " + std::to_string(trabalho.paginasRestantes) +
                                 " de " + std::to_string(trabalho.totalPaginas) +
                                 " páginas restantes (motivo: " + nomeDoMotivo(motivo) + ")";
    // [C++] Este par de chaves { } cria um bloco só para limitar a vida da "trava": ao sair do bloco o
    //       lock_guard destrava. É exatamente o formato "synchronized(mutexFila) { ... }" do Java.
    {
        // [SO: MUTEX] Região crítica curta: só a inserção.
        std::lock_guard<std::mutex> trava(mutexFila);
        // [SO: ESTADOS] IMPRIMINDO -> PRONTO (volta para a fila, perto da frente, com as páginas que faltam).
        // A vaga continua dele: não precisa fazer DOWN(vagas) de novo.
        inserirNaFila(std::move(trabalho));
    }
    monitor.registrar(TipoEvento::TRABALHO_DEVOLVIDO, nome, mensagem);
    // [SO: SEMÁFORO] UP(trabalhosProntos): há de novo um trabalho na fila para o Escalonador.
    trabalhosProntos.release();
}

// -----------------------------------------------------------------------------------------------------
// enviarParaDLQ: o trabalho falhou vezes demais. Vai para a "Dead Letter Queue" (fila de mortos).
// -----------------------------------------------------------------------------------------------------
void Spooler::enviarParaDLQ(TrabalhoImpressao trabalho, MotivoInterrupcao motivo) {
    // [SO: ESTADOS] IMPRIMINDO -> FALHOU.
    trabalho.estado = EstadoTrabalho::FALHOU;
    trabalho.entrouNaDLQEm = relogio.agora();
    trabalho.motivoDaFalha = "atingiu o limite de " + std::to_string(config.limiteDeFalhas) +
                             " falhas; última: " + nomeDoMotivo(motivo) + " na " + trabalho.impressora;
    const std::string mensagem = trabalho.motivoDaFalha + " | páginas preservadas: " +
                                 std::to_string(trabalho.paginasImpressas()) + "/" +
                                 std::to_string(trabalho.totalPaginas);
    // Sai do spool: vai para a lista "dlq" e devolve a vaga.
    sairDoSpool(std::move(trabalho), dlq, TipoEvento::TRABALHO_NA_DLQ, mensagem);
}

// -----------------------------------------------------------------------------------------------------
// sairDoSpool: código comum a "concluiu" e "foi para a DLQ": o trabalho deixa de ocupar vaga.
// [C++] "std::vector<TrabalhoImpressao>& destino" = referência para a lista onde ele vai ser guardado
//       (concluidos ou dlq). Sem o "&", o método receberia uma CÓPIA da lista e a original não mudaria.
// -----------------------------------------------------------------------------------------------------
void Spooler::sairDoSpool(TrabalhoImpressao trabalho, std::vector<TrabalhoImpressao>& destino,
                          TipoEvento evento, const std::string& mensagem) {
    const std::string nome = nomeDoTrabalho(trabalho.id);
    {
        // [SO: MUTEX] Região crítica: mudança das listas e da ocupação.
        std::lock_guard<std::mutex> trava(mutexFila);
        destino.push_back(std::move(trabalho));   // push_back ≈ add() / Add()
        ocupacao--;
    }
    monitor.registrar(evento, nome, mensagem);
    // [SO: SEMÁFORO] UP(vagas): a vaga volta a ficar livre. Se algum Processo estava bloqueado esperando
    // vaga (spool cheio), ele pode continuar.
    vagas.release();
}

// -----------------------------------------------------------------------------------------------------
// reenviarDaDLQ: o usuário pediu para tentar de novo um trabalho da DLQ.
// Funciona como um "produtor": precisa de uma vaga (DOWN) e avisa o consumidor (UP).
// -----------------------------------------------------------------------------------------------------
bool Spooler::reenviarDaDLQ(int idTrabalho, std::string& erro) {
    // [SO: SEMÁFORO] DOWN(vagas) sem esperar: se o spool estiver cheio, recusa na hora.
    if (!vagas.try_acquire()) {
        erro = "spool cheio; tente de novo quando abrir vaga";
        return false;
    }

    // [SO: MUTEX] Região crítica.
    std::unique_lock<std::mutex> trava(mutexFila);
    // Procura o trabalho na DLQ pelo id.
    const auto item = std::find_if(dlq.begin(), dlq.end(),
                                   [&](const TrabalhoImpressao& t) { return t.id == idTrabalho; });
    // [C++] "item == dlq.end()" = "não achou" (end() é a posição "depois do último", ≈ índice -1).
    if (encerrando || item == dlq.end()) {
        erro = encerrando ? SISTEMA_ENCERRANDO
                          : "o trabalho " + nomeDoTrabalho(idTrabalho) + " não está na DLQ";
        trava.unlock();
        // [SO: SEMÁFORO] UP(vagas): devolve a vaga que não vai ser usada.
        vagas.release();
        return false;
    }

    // [C++] "*item" = o elemento nessa posição (o "*" acessa o que o iterador aponta). Aqui é uma CÓPIA.
    TrabalhoImpressao trabalho = *item;
    dlq.erase(item);
    trabalho.falhas = 0;               // ganha uma nova chance: zera o contador de falhas
    trabalho.motivoDaFalha.clear();

    const int paginasRestantes = trabalho.paginasRestantes;
    ocupacao++;
    inserirNaFila(std::move(trabalho));  // volta como PRONTO, na posição da sua ordem de chegada
    trava.unlock();

    monitor.registrar(TipoEvento::TRABALHO_REENVIADO, nomeDoTrabalho(idTrabalho),
                      "reenviado manualmente da DLQ para a fila (" + std::to_string(paginasRestantes) +
                          " páginas restantes)");
    // [SO: SEMÁFORO] UP(trabalhosProntos): mais um trabalho na fila.
    trabalhosProntos.release();
    return true;
}

// -----------------------------------------------------------------------------------------------------
// encerrar: faz o "corte". Depois dele nenhum trabalho novo entra na fila.
// -----------------------------------------------------------------------------------------------------
void Spooler::encerrar() {
    {
        // O corte é feito COM a trava da fila, a mesma que a inserção usa para conferir "encerrando".
        std::lock_guard<std::mutex> trava(mutexFila);
        if (encerrando) return;     // já encerrado: não faz nada (pode ser chamado mais de uma vez)
        encerrando = true;
    }
    // [SO: SEMÁFORO] UP extra em trabalhosProntos só para ACORDAR o Escalonador, que pode estar dormindo
    // em aguardarTrabalhoPronto(). Ele acorda, vê "encerrando" e termina.
    // Repare que NÃO fazemos UP em "vagas": quem espera vaga percebe o encerramento sozinho (esperarVaga).
    trabalhosProntos.release();
}

// -----------------------------------------------------------------------------------------------------
// foto: copia o estado atual para quem quer mostrar na tela (CLI/GUI/métricas).
// -----------------------------------------------------------------------------------------------------
FotoSpooler Spooler::foto() const {
    // [SO: MUTEX] Lê tudo de uma vez com a trava: a foto é CONSISTENTE (nunca pega a fila "pela metade").
    std::lock_guard<std::mutex> trava(mutexFila);
    FotoSpooler foto;
    foto.fila.assign(fila.begin(), fila.end());   // copia a deque para um vector
    foto.concluidos = concluidos;                 // [C++] "=" entre vectors COPIA a lista inteira
    foto.dlq = dlq;
    foto.capacidade = config.capacidadeDoSpool;
    foto.ocupacao = ocupacao;
    foto.picoDaFila = picoDaFila;
    foto.picoDeOcupacao = picoDeOcupacao;
    return foto;
}
