// =====================================================================================================
// ARQUIVO: CenariosDeRobustez.cpp
//
// O QUE É: os cenários 17 a 24, os testes "difíceis". Eles provocam CORRIDAS de propósito (várias
// threads fazendo coisas conflitantes ao mesmo tempo, repetidas dezenas de vezes) e conferem que nada
// se perde, nada se repete e nenhuma thread fica presa.
//
// POR QUE REPETIR TANTAS VEZES (as "RODADAS")? Um erro de concorrência pode aparecer só em 1 de cada
// 100 execuções, dependendo de como o SO intercalou as threads. Repetir aumenta a chance de pegá-lo.
//
// MAPA RÁPIDO:
//   17 encerramento com produtores presos no semáforo · 18 encerramento no meio do caos
//   19 ciclo de vida das threads (remoção x encerramento, encerrar() simultâneo)
//   20 falhas e remoções disputando a mesma impressora · 21 contagem exata das vagas (semáforo)
//   22 validação das entradas · 23 log e Prometheus (troca atômica de arquivo) · 24 ordem e desempates
// =====================================================================================================
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>   // pastas e arquivos (≈ java.nio.file / System.IO)
#include <fstream>      // ler e gravar arquivos (≈ FileReader / StreamReader)
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <system_error>
#include <thread>

#include "interface/LeituraDeNumeros.hpp"
#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"
#include "testes/Ferramentas.hpp"

namespace arquivos = std::filesystem;   // apelido curto

namespace cenarios {
namespace {
// Conta quantos eventos têm "trecho" na mensagem (usado para conferir o que o sistema avisou).
long long contarMensagens(const PrintFlow& sistema, const std::string& trecho) {
    const std::vector<Evento> eventos = sistema.foto(10000).eventos;
    return std::count_if(eventos.begin(), eventos.end(),
                         [&](const Evento& e) { return e.mensagem.find(trecho) != std::string::npos; });
}

// Confere as INVARIANTES do sistema (regras que precisam valer sempre, aconteça o que acontecer):
//   - todo trabalho recebido está em algum lugar (fila, concluídos ou DLQ): nada perdido;
//   - nenhum id aparece duas vezes: nada repetido;
//   - as páginas somadas dos trabalhos = páginas confirmadas pelas impressoras;
//   - a ocupação do spool = tamanho da fila, e nunca passou da capacidade (o semáforo "vagas" está certo);
//   - todos os processos (threads produtoras) terminaram.
// Devolve "" se está tudo certo, ou a descrição do primeiro problema encontrado.
std::string procurarProblema(const FotoSistema& foto) {
    const FotoSpooler& spooler = foto.spooler;
    std::set<int> ids;
    long long trabalhos = 0;
    long long paginas = 0;
    for (const auto* lista : {&spooler.fila, &spooler.concluidos, &spooler.dlq}) {
        for (const TrabalhoImpressao& t : *lista) {
            ids.insert(t.id);
            trabalhos++;
            paginas += t.paginasImpressas();
        }
    }
    if (trabalhos != foto.contagem(TipoEvento::TRABALHO_RECEBIDO)) return "trabalho perdido";
    if (static_cast<long long>(ids.size()) != trabalhos) return "trabalho repetido";
    if (paginas != foto.paginasImpressas) return "página perdida ou repetida";
    if (spooler.ocupacao != static_cast<int>(spooler.fila.size())) return "ocupação errada";
    if (spooler.picoDeOcupacao > spooler.capacidade) return "capacidade ultrapassada";
    for (const FotoProcesso& processo : foto.processos) {
        if (processo.estado != EstadoProcesso::ENCERRADO) return processo.nome + " não terminou";
    }
    return "";
}

void verificarConsistencia(Verificacao& v, const PrintFlow& sistema) {
    const std::string problema = procurarProblema(sistema.foto());
    v.verificar(problema.empty(), problema.empty() ? "trabalhos, páginas, ocupação e processos consistentes"
                                                   : "inconsistência: " + problema);
}

// BANCADA DO SPOOLER: testa o Spooler SOZINHO, sem impressoras nem escalonador (≈ um teste de unidade).
// O próprio teste faz o papel do consumidor: retira trabalhos, devolve, conclui, manda para a DLQ.
// Assim dá para controlar exatamente quantas vagas do semáforo foram usadas e devolvidas.
struct BancadaDoSpooler {
    static Configuracao configurar(int capacidade) {
        Configuracao config = configuracaoDeTeste(20.0);
        config.capacidadeDoSpool = capacidade;
        config.esperaMaximaPorVaga = 0.0;
        config.limiteDeFalhas = 1;
        return config;
    }

    explicit BancadaDoSpooler(int capacidade) : config(configurar(capacidade)) {}

    bool enviar(int paginas = 1) { return spooler.enviarTrabalho(1, "P1", "doc.pdf", paginas).has_value(); }

    // [SO: SEMÁFORO] aguardarTrabalhoPronto = DOWN em "trabalhosProntos" (espera ter algo na fila).
    TrabalhoImpressao retirar(PoliticaEscalonamento politica = PoliticaEscalonamento::FIFO) {
        spooler.aguardarTrabalhoPronto();
        return spooler.retirarProximoTrabalho(politica, "Teste");
    }

    int criarNaDLQ() {
        enviar();
        const TrabalhoImpressao trabalho = retirar();
        spooler.devolverTrabalho(trabalho, MotivoInterrupcao::FALHA_DA_IMPRESSORA);
        return trabalho.id;
    }

    // Envia até o spool recusar e devolve quantos couberam = quantas vagas estavam livres.
    // É assim que os testes "contam" as vagas do semáforo por fora.
    int ocuparTodasAsVagas() {
        int vagas = 0;
        while (enviar()) vagas++;
        return vagas;
    }

    // [C++] Os campos são criados NA ORDEM em que aparecem aqui: config, relogio, monitor e spooler.
    //       A ordem importa, porque cada um usa os anteriores.
    const Configuracao config;
    const Relogio relogio{config.msReaisPorSegundoSimulado};
    Monitoramento monitor{relogio, 100, true};
    Spooler spooler{config, relogio, monitor};
};

// CENÁRIO 17, PARTE A · Produtores bloqueados no encerramento
// PROVA: capacidade 3 e 8 produtores: 3 entram e 5 ficam PRESOS no semáforo "vagas". encerrar() acorda
// os 5 (eles desistem com o motivo "encerramento") em menos de 3 s, os 3 aceitos continuam na fila e,
// depois disso, o sistema não aceita mais nada.
// [SO: SEMÁFORO] uma thread presa num DOWN só sai se alguém acordá-la; o encerramento faz isso.
// [SO: JOIN] só depois de acordadas as threads podem terminar e receber join.
void produtoresBloqueadosNoEncerramento(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 3;
    config.esperaMaximaPorVaga = 100000.0;
    SistemaDeTeste sistema(config);

    v.passo("Parte A: capacidade 3, sem impressoras; 8 processos enviam 1 trabalho cada");
    for (int p = 1; p <= 8; p++) sistema.criarProcesso("P" + std::to_string(p), criarLote("doc", 1, 1));
    v.verificar(esperarAte([&] { return sistema.foto().contagem(TipoEvento::FILA_CHEIA) == 5; }),
                "3 trabalhos entraram e 5 produtores ficaram bloqueados no semáforo 'vagas'");

    const double ms = sistema.medirEncerramento();
    v.verificar(ms < 3000.0, "encerrar() levou " + decimal(ms, 0) + " ms: os 5 produtores desistiram");
    v.verificar(contarMensagens(sistema, "rejeitado: o sistema está sendo encerrado") == 5,
                "os 5 foram informados de que o motivo é o encerramento");
    v.verificar(sistema.foto().spooler.fila.size() == 3, "os 3 trabalhos aceitos continuam na fila");
    verificarConsistencia(v, sistema);

    std::string erro;
    v.verificar(sistema.criarProcesso("Atrasado", criarLote("doc", 1, 1)) == 0 &&
                    sistema.adicionarWorker("atrasado") == 0 && sistema.adicionarImpressora("Atrasada", 1.0) == 0 &&
                    !sistema.reenviarDaDLQ(1, erro),
                "depois do encerramento, o sistema não aceita mais nada");
}

// CENÁRIO 17, PARTE B · O "corte" do encerramento é atômico
// PROVA: 100 vezes, 8 threads enviam sem parar e uma 9ª thread chama encerrar(). Depois que encerrar()
// volta, a fila NÃO cresce mais, e nela só estão os que foram aceitos (nem um a mais, nem um a menos).
// [SO: MUTEX] a marca "encerrando" é ligada e conferida DENTRO da mesma região crítica que insere na
// fila; por isso não existe um "meio-termo" em que um envio escape depois do corte.
// [SO: ATÔMICO] "aceitos" é std::atomic<int>: 8 threads somam nele ao mesmo tempo sem perder contagem.
void nadaEntraDepoisDoEncerramento(Verificacao& v) {
    const int RODADAS = 100;
    v.passo("Parte B: 100 vezes, encerra o Spooler enquanto 8 threads enviam sem parar");
    int rodadasCertas = 0;
    for (int rodada = 0; rodada < RODADAS; rodada++) {
        BancadaDoSpooler bancada(100000);
        std::atomic<int> aceitos{0};
        size_t filaNoEncerramento = 0;
        // Threads 1 a 8: produtores. Thread 0: espera 20 envios e então encerra o Spooler.
        emParalelo(9, [&](int i) {
            if (i > 0) {
                while (bancada.enviar()) aceitos++;
                return;
            }
            // yield() = "cede a CPU para outra thread" (≈ Thread.yield() / Thread.Yield()).
            while (aceitos < 20) std::this_thread::yield();
            bancada.spooler.encerrar();
            filaNoEncerramento = bancada.spooler.foto().fila.size();
        });
        const FotoSpooler foto = bancada.spooler.foto();
        const bool filaParada = foto.fila.size() == filaNoEncerramento;
        if (filaParada && foto.fila.size() == static_cast<size_t>(aceitos) && foto.ocupacao == aceitos) rodadasCertas++;
    }
    v.verificar(rodadasCertas == RODADAS,
                "a fila não cresceu depois de encerrar(), e só ficou nela quem foi aceito (" +
                    std::to_string(rodadasCertas) + "/" + std::to_string(RODADAS) + ")");
}

// O cenário 17 roda as partes A e B.
void encerramentoComSpoolCheio(Verificacao& v) {
    produtoresBloqueadosNoEncerramento(v);
    nadaEntraDepoisDoEncerramento(v);
}

// Uma rodada do cenário 18: 6 produtores, 2 impressoras e uma thread de "caos" que falha, repara e
// reenvia da DLQ sem parar. Encerra depois de "concluidosAntes" trabalhos e confere as invariantes.
std::string encerrarNoMeioDoTrabalho(size_t concluidosAntes) {
    Configuracao config = configuracaoDeTeste(2.0);
    config.capacidadeDoSpool = 4;
    config.esperaMaximaPorVaga = 100000.0;
    config.limiteDeFalhas = 1;
    SistemaDeTeste sistema(config, false);
    const int idA = sistema.adicionarImpressora("A", 20.0);
    sistema.adicionarImpressora("B", 30.0);
    for (int p = 1; p <= 6; p++) sistema.criarProcesso("", criarLote("doc", 10, 1 + p % 3));

    // [SO: THREAD] std::jthread com stop_token = thread com CANCELAMENTO COOPERATIVO (≈ CancellationToken
    // do C# / Thread.interrupt() verificado no laço em Java). Quando "caos" é destruído (no fim desta
    // função), o destrutor pede a parada (request_stop) e faz join. Como "caos" foi criado DEPOIS de
    // "sistema", ele é destruído ANTES: a thread para de usar o sistema antes de o sistema morrer.
    std::jthread caos([&](std::stop_token parar) {
        std::string erro;
        while (!parar.stop_requested()) {
            sistema.falharImpressora(idA);
            sistema.repararImpressora(idA);
            for (const TrabalhoImpressao& t : sistema.foto().spooler.dlq) sistema.reenviarDaDLQ(t.id, erro);
        }
    });
    esperarAte([&] { return sistema.foto().spooler.concluidos.size() >= concluidosAntes; });
    sistema.encerrar();
    return procurarProblema(sistema.foto());
}

// CENÁRIO 18 · Encerramento sob carga
// PROVA: 20 rodadas encerrando em momentos diferentes (depois de 0, 1, 2... trabalhos concluídos), com
// envios, conclusões, falhas, reparos e reenvios acontecendo ao mesmo tempo. Em todas, as invariantes
// valem: nenhum trabalho ou página perdido ou repetido.
// [SO: MUTEX] [SO: DEADLOCK] [SO: JOIN] o encerramento é seguro em QUALQUER instante, não só no "fácil".
void encerramentoSobCarga(Verificacao& v) {
    const int RODADAS = 20;
    v.passo("20 rodadas: encerra durante envios, conclusões, falhas, reparos e reenvios da DLQ");
    int consistentes = 0;
    for (int rodada = 0; rodada < RODADAS; rodada++) {
        const std::string problema = encerrarNoMeioDoTrabalho(static_cast<size_t>(rodada));
        if (problema.empty()) consistentes++;
        else v.info("rodada " + std::to_string(rodada + 1) + ": " + problema);
    }
    v.verificar(consistentes == RODADAS, std::to_string(consistentes) + "/" + std::to_string(RODADAS) +
                                             " rodadas sem trabalho ou página perdidos ou repetidos");
}

// CENÁRIO 19, PARTE A · encerrar() durante uma remoção GRACIOSA
// Remoção graciosa = "tire a impressora, mas deixe-a terminar o trabalho atual" (aqui, ~30 s reais).
// PROVA: encerrar() não fica esperando esses 30 s: ele INTERROMPE a impressora, espera ela devolver o
// trabalho à fila (sem contar falha) e só então termina.
// [SO: INTERRUPÇÃO] [SO: JOIN]
void encerrarDuranteRemocaoGraciosa(Verificacao& v) {
    v.passo("Parte A: encerrar() durante uma remoção GRACIOSA (trabalho de 3000 páginas, ~30 s reais)");
    SistemaDeTeste sistema(configuracaoDeTeste(20.0), false);
    const int idA = sistema.adicionarImpressora("A", 2.0);
    sistema.criarProcesso("P1", {{"longo.pdf", 3000}});
    sistema.esperarImpressao(idA);
    std::jthread remocao([&] { sistema.removerImpressora(idA, true); });
    esperarAte([&] { return !acharImpressora(sistema.foto(), idA); });
    const long long paginasAntes = sistema.foto().paginasImpressas;
    v.verificar(esperarAte([&] { return sistema.foto().paginasImpressas > paginasAntes; }),
                "a impressora já saiu do registro e continua confirmando páginas");

    // Truque de teste: quando o evento "interrompido" acontece, a thread que o gerou dorme 300 ms. Isso
    // ALARGA a janela da corrida, para provar que encerrar() realmente espera a devolução do trabalho.
    sistema.monitoramento().definirOuvinte([](const Evento& evento) {
        if (evento.tipo == TipoEvento::TRABALHO_INTERROMPIDO) std::this_thread::sleep_for(std::chrono::milliseconds(300));
    });
    const double ms = sistema.medirEncerramento();
    remocao.join();
    v.verificar(ms < 3000.0, "encerrar() interrompeu a remoção graciosa em vez de esperar o trabalho terminar");
    v.verificar(contarMensagens(sistema, "1 preservado(s) na fila") == 1,
                "encerrar() esperou essa impressora devolver o trabalho antes de terminar");
    const FotoSpooler spooler = sistema.foto().spooler;
    v.verificar(spooler.fila.size() == 1 && spooler.fila[0].falhas == 0 && spooler.fila[0].interrupcoes == 1,
                "o trabalho voltou para a fila sem contar falha");
    verificarConsistencia(v, sistema);
}

// CENÁRIO 19, PARTE B · 4 threads chamam encerrar() ao mesmo tempo
// PROVA: o encerramento acontece UMA vez só, e todas as 4 chamadas só retornam depois que ele terminou
// (nenhuma volta "cedo" achando que já acabou). Depois, iniciar() não ressuscita o sistema.
// [SO: MUTEX] o ciclo de vida (iniciar/encerrar) é protegido por um mutex próprio (mutexCicloDeVida).
void encerrarVariasVezes(Verificacao& v) {
    v.passo("Parte B: 4 threads chamam encerrar() ao mesmo tempo, com um produtor bloqueado");
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 1;
    config.esperaMaximaPorVaga = 100000.0;
    SistemaDeTeste sistema(config, false);
    sistema.criarProcesso("P1", criarLote("doc", 2, 1));
    esperarAte([&] { return sistema.foto().contagem(TipoEvento::FILA_CHEIA) == 1; });

    std::atomic<int> viramOFim{0};
    emParalelo(4, [&](int) {
        sistema.encerrar();
        if (contarMensagens(sistema, "encerrado: todas as threads terminaram") == 1) viramOFim++;
    });
    v.verificar(viramOFim == 4, "todas só retornaram depois do fim, e ele aconteceu uma única vez");
    sistema.iniciar();
    v.verificar(sistema.adicionarWorker("novo") == 0, "depois de encerrado, o sistema não volta a funcionar");
}

// CENÁRIO 19, PARTE C · O worker cai durante uma remoção graciosa
// PROVA: sem comunicação com o worker, esperar o trabalho terminar não faz sentido: a remoção vira
// IMEDIATA e o trabalho volta à fila com o progresso, sem contar falha.
// [SO: TOLERÂNCIA A FALHAS] [SO: CHECKPOINT]
void workerCaiDuranteRemocaoGraciosa(Verificacao& v) {
    v.passo("Parte C: o worker para de responder durante uma remoção graciosa");
    SistemaDeTeste sistema(configuracaoDeTeste(20.0), false);
    const int idWorker = sistema.adicionarWorker("worker-1");
    const int idA = sistema.adicionarImpressora("A", 2.0, idWorker);
    sistema.criarProcesso("P1", {{"longo.pdf", 3000}});
    esperarAte([&] { return sistema.foto().paginasImpressas >= 1; });
    std::jthread remocao([&] { sistema.removerImpressora(idA, true); });
    esperarAte([&] { return !acharImpressora(sistema.foto(), idA); });
    sistema.simularFalhaDoWorker(idWorker);
    remocao.join();

    const FotoSistema foto = sistema.foto();
    v.verificar(foto.spooler.fila.size() == 1 && foto.spooler.fila[0].falhas == 0 &&
                    foto.spooler.fila[0].paginasImpressas() == foto.paginasImpressas,
                "sem comunicação, a remoção virou imediata e o trabalho voltou com o progresso");
}

void cicloDeVidaDasThreads(Verificacao& v) {
    encerrarDuranteRemocaoGraciosa(v);
    encerrarVariasVezes(v);
    workerCaiDuranteRemocaoGraciosa(v);
}

// CENÁRIO 20, PARTE A · Falha seguida de remoção
// PROVA: 30 vezes, a impressora falha e logo em seguida é removida. As duas coisas querem interromper o
// mesmo trabalho; vale o PRIMEIRO motivo (a falha), então nenhuma das 30 falhas é "apagada" pela remoção.
// [SO: INTERRUPÇÃO] o primeiro motivo de interrupção registrado é o que vale (ver Impressora.cpp).
void falhaSeguidaDeRemocao(Verificacao& v) {
    const int RODADAS = 30;
    v.passo("Parte A: 30 vezes, a impressora falha e é removida logo em seguida");
    Configuracao config = configuracaoDeTeste(5.0);
    config.limiteDeFalhas = 0;   // 0 = sem limite (o trabalho nunca vai para a DLQ neste teste)
    SistemaDeTeste sistema(config, false);
    sistema.criarProcesso("P1", {{"azarado.pdf", 50000}});
    for (int i = 1; i <= RODADAS; i++) {
        const int id = sistema.adicionarImpressora("", 1.0);
        sistema.esperarImpressao(id);
        sistema.falharImpressora(id);
        sistema.removerImpressora(id);
    }
    const auto t = acharTrabalho(sistema.foto().spooler.fila, "azarado.pdf");
    v.verificar(t && t->falhas == RODADAS, "a remoção nunca apagou uma falha: " + std::to_string(t ? t->falhas : 0) +
                                               "/" + std::to_string(RODADAS) + " contadas");
}

// CENÁRIO 20, PARTE B · Remoção disputando com a conclusão
// PROVA: 40 vezes, a impressora é removida bem perto do instante em que termina um trabalho de 1 página
// (a pausa de 0 a 2,1 ms varia para acertar momentos diferentes). Cada trabalho é concluído UMA vez:
// ou a impressora terminou antes (concluído) ou foi interrompida antes (volta para a fila), nunca os dois.
// [SO: MUTEX] "concluir" e "interromper" são decididos dentro da mesma região crítica da impressora.
void remocaoJuntoComConclusao(Verificacao& v) {
    const int RODADAS = 40;
    v.passo("Parte B: 40 remoções disputando com a conclusão de um trabalho de 1 página");
    SistemaDeTeste sistema(configuracaoDeTeste(5.0), false);
    for (int i = 1; i <= RODADAS; i++) {
        const int id = sistema.adicionarImpressora("", 2.5);
        sistema.criarProcesso("", criarLote("pagina", 1, 1));
        esperarAte([&] {
            const auto impressora = acharImpressora(sistema.foto(), id);
            return impressora && (impressora->trabalho || impressora->trabalhosConcluidos > 0);
        });
        std::this_thread::sleep_for(std::chrono::microseconds(300 * (i % 8)));
        sistema.removerImpressora(id);
    }
    sistema.adicionarImpressora("Final", 1000.0);
    v.verificar(sistema.esperarConcluidos(RODADAS) && sistema.foto().paginasImpressas == RODADAS,
                "os 40 trabalhos foram concluídos uma única vez, com 40 páginas no total");
    sistema.encerrar();
    verificarConsistencia(v, sistema);
}

// CENÁRIO 20, PARTE C · 4 threads disputam a MESMA impressora
// PROVA: 2 threads tentam remover, 1 falha 50 vezes e 1 repara 50 vezes, tudo ao mesmo tempo. Cada
// impressora é removida EXATAMENTE uma vez (das duas que tentam remover, só uma consegue) e no fim as
// invariantes valem.
// [SO: MUTEX] a remoção em duas fases (tirar do registro sob trava; join fora da trava) evita que dois
// removedores destruam o mesmo objeto e evita deadlock.
void disputaPelaMesmaImpressora(Verificacao& v) {
    const int RODADAS = 20;
    v.passo("Parte C: 20 vezes, 4 threads removem, falham e reparam a MESMA impressora");
    Configuracao config = configuracaoDeTeste(5.0);
    config.limiteDeFalhas = 0;
    SistemaDeTeste sistema(config, false);
    sistema.criarProcesso("P1", {{"disputado.pdf", 50000}});
    std::atomic<int> remocoes{0};
    for (int i = 1; i <= RODADAS; i++) {
        const int id = sistema.adicionarImpressora("", 50.0);
        emParalelo(4, [&](int thread) {
            if (thread < 2) {
                if (sistema.removerImpressora(id)) remocoes++;
                return;
            }
            for (int k = 0; k < 50; k++) {
                if (thread == 2) sistema.falharImpressora(id);
                else sistema.repararImpressora(id);
            }
        });
    }
    v.verificar(remocoes == RODADAS, "cada impressora foi removida exatamente uma vez (" +
                                         std::to_string(remocoes) + "/" + std::to_string(RODADAS) + ")");
    sistema.encerrar();
    verificarConsistencia(v, sistema);
}

// CENÁRIO 20, PARTE D · Um worker "mudo" não se recupera sozinho
// PROVA: mesmo com uma configuração estranha (timeoutOffline menor que limiteDegradado), um worker que
// não manda heartbeat fica OFFLINE e NÃO passa para RECOVERING por engano. Só volta quando responde.
// [SO: ESTADOS] a máquina de estados do Verificador de Saúde só avança com heartbeat de verdade.
void workerMudoNaoSeRecupera(Verificacao& v) {
    v.passo("Parte D: com timeoutOffline < limiteDegradado, um worker mudo não pode \"se recuperar\" sozinho");
    Configuracao config = configuracaoDeTeste(20.0);
    config.intervaloHeartbeat = 0.2;
    config.limiteDegradado = 1000.0;
    config.timeoutOffline = 1.0;
    config.heartbeatsParaRecuperar = 1;
    SistemaDeTeste sistema(config, false);
    const int idWorker = sistema.adicionarWorker("worker-1");
    const auto estado = [&] { return sistema.foto().workers.front().estado; };

    sistema.simularFalhaDoWorker(idWorker);
    const bool caiu = esperarAte([&] { return estado() == EstadoWorker::OFFLINE; });
    sistema.relogio().dormir(5.0);
    v.verificar(caiu && estado() == EstadoWorker::OFFLINE &&
                    sistema.foto().contagem(TipoEvento::WORKER_RECUPERANDO) == 0,
                "sem heartbeat, o worker continuou OFFLINE");
    sistema.recuperarWorker(idWorker);
    v.verificar(esperarAte([&] { return estado() == EstadoWorker::ONLINE; }),
                "quando ele volta a responder, recupera normalmente");
}

// O cenário 20 roda as partes A, B, C e D.
void falhasERemocoesConcorrentes(Verificacao& v) {
    falhaSeguidaDeRemocao(v);
    remocaoJuntoComConclusao(v);
    disputaPelaMesmaImpressora(v);
    workerMudoNaoSeRecupera(v);
}

// CENÁRIO 21 · Vagas e reenvios da DLQ (partes A a E abaixo)
// [SO: SEMÁFORO] O ponto central: a contagem do semáforo "vagas" precisa ficar EXATA. Cada vaga pega
// (DOWN) tem que ser devolvida (UP) exatamente uma vez. Se uma vaga "vazar" (DOWN sem UP), a capacidade
// diminui para sempre; se sobrar um UP, o spool passa da capacidade. Os testes contam as vagas com
// ocuparTodasAsVagas() para provar que a conta fecha.

// Reenvia cada id da lista numa thread própria, todas ao mesmo tempo. Devolve quantos deram certo.
int reenviarEmParalelo(BancadaDoSpooler& bancada, const std::vector<int>& ids) {
    std::atomic<int> reenviados{0};
    emParalelo(static_cast<int>(ids.size()), [&](int i) {
        std::string erro;
        if (bancada.spooler.reenviarDaDLQ(ids[static_cast<size_t>(i)], erro)) reenviados++;
    });
    return reenviados;
}

// PARTE A: 8 threads reenviam o MESMO trabalho. Só 1 consegue; as outras 7 vagas pegas são devolvidas.
void reenviosDoMesmoTrabalho(Verificacao& v) {
    v.passo("Parte A: 8 threads reenviam o MESMO trabalho ao mesmo tempo (capacidade 10)");
    BancadaDoSpooler bancada(10);
    const int id = bancada.criarNaDLQ();
    const int reenviados = reenviarEmParalelo(bancada, std::vector<int>(8, id));
    const FotoSpooler foto = bancada.spooler.foto();
    v.verificar(reenviados == 1 && foto.fila.size() == 1 && foto.dlq.empty(),
                "só 1 reenvio deu certo; o trabalho está uma única vez na fila");
    v.verificar(foto.fila.size() == 1 && foto.fila[0].falhas == 0 && foto.fila[0].estado == EstadoTrabalho::PRONTO,
                "ele voltou como PRONTO e com as falhas zeradas");
    v.verificar(bancada.ocuparTodasAsVagas() == 9, "as outras vagas foram devolvidas: ainda cabem 9 trabalhos");
}

// PARTE B: sem vaga, o reenvio é recusado e o trabalho continua na DLQ; com vaga, funciona.
void reenvioComSpoolCheio(Verificacao& v) {
    v.passo("Parte B: o spool está cheio na hora do reenvio (capacidade 1)");
    BancadaDoSpooler bancada(1);
    const int id = bancada.criarNaDLQ();
    bancada.enviar();
    std::string erro;
    const bool reenviou = bancada.spooler.reenviarDaDLQ(id, erro);
    v.verificar(!reenviou && bancada.spooler.foto().dlq.size() == 1,
                "reenvio recusado (" + erro + ") e trabalho preservado na DLQ");
    bancada.spooler.concluirTrabalho(bancada.retirar());
    v.verificar(bancada.spooler.reenviarDaDLQ(id, erro) && bancada.spooler.foto().dlq.empty(),
                "com a vaga livre, o reenvio funcionou");
    v.verificar(bancada.ocuparTodasAsVagas() == 0, "o spool ficou cheio: não sobrou vaga a mais");
}

// PARTE C: 6 reenvios simultâneos e só 3 vagas: 3 entram, 3 ficam na DLQ, nenhum some.
void maisReenviosQueVagas(Verificacao& v) {
    v.passo("Parte C: 6 trabalhos na DLQ, 6 reenvios simultâneos e só 3 vagas");
    BancadaDoSpooler bancada(3);
    std::vector<int> ids;
    for (int i = 0; i < 6; i++) ids.push_back(bancada.criarNaDLQ());
    const int reenviados = reenviarEmParalelo(bancada, ids);
    const FotoSpooler foto = bancada.spooler.foto();
    std::set<int> encontrados;
    for (const TrabalhoImpressao& t : foto.fila) encontrados.insert(t.id);
    for (const TrabalhoImpressao& t : foto.dlq) encontrados.insert(t.id);
    v.verificar(reenviados == 3 && foto.fila.size() == 3 && foto.dlq.size() == 3 && encontrados.size() == 6,
                "3 na fila + 3 na DLQ = os mesmos 6 trabalhos, sem perda nem repetição");
    v.verificar(bancada.ocuparTodasAsVagas() == 0, "o spool ficou cheio: não sobrou vaga a mais");
}

// PARTE D: um trabalho interrompido volta para a fila com a MESMA vaga (não pega outra nem devolve).
void vagaDoTrabalhoInterrompido(Verificacao& v) {
    v.passo("Parte D: um trabalho interrompido volta para a fila (capacidade 3)");
    BancadaDoSpooler bancada(3);
    bancada.enviar();
    bancada.spooler.devolverTrabalho(bancada.retirar(), MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
    v.verificar(bancada.ocuparTodasAsVagas() == 2, "ele continua com a mesma vaga: ainda cabem 2 trabalhos");
}

// PARTE E: depois do encerramento, o reenvio é recusado e o trabalho fica guardado na DLQ.
void reenvioDepoisDoEncerramento(Verificacao& v) {
    v.passo("Parte E: reenvio depois do encerramento");
    BancadaDoSpooler bancada(3);
    const int id = bancada.criarNaDLQ();
    bancada.spooler.encerrar();
    std::string erro;
    const bool reenviou = bancada.spooler.reenviarDaDLQ(id, erro);
    const FotoSpooler foto = bancada.spooler.foto();
    v.verificar(!reenviou && foto.dlq.size() == 1 && foto.fila.empty(),
                "reenvio recusado (" + erro + ") e trabalho preservado na DLQ");
}

void vagasEReenvios(Verificacao& v) {
    reenviosDoMesmoTrabalho(v);
    reenvioComSpoolCheio(v);
    maisReenviosQueVagas(v);
    vagaDoTrabalhoInterrompido(v);
    reenvioDepoisDoEncerramento(v);
}

// CENÁRIO 22 · Validação das entradas (não é concorrência: é robustez)
// PROVA: todo valor que entra no sistema (configuração, números digitados, pedidos, velocidades) é
// conferido; valores absurdos (NaN, infinito, negativos, grandes demais) são recusados com mensagem,
// em vez de causar travamento ou comportamento indefinido.
// NaN = "Not a Number" (≈ Double.NaN), resultado de contas como 0.0/0.0.
const double NAO_E_NUMERO = std::numeric_limits<double>::quiet_NaN();
const double INFINITO = std::numeric_limits<double>::infinity();

void validarCampos(Verificacao& v) {
    v.passo("Configuração: cada campo aceita os dois limites e recusa abaixo, acima, NaN e infinito");
    // [C++] "double Configuracao::*campo" é um PONTEIRO PARA CAMPO: aponta para "qual campo" da
    //       Configuracao testar (≈ um java.lang.reflect.Field / PropertyInfo do C#, mas sem reflexão).
    //       "config.*(c.campo) = valor" escreve nesse campo do objeto config.
    struct CampoReal {
        std::string nome;
        double Configuracao::*campo;
        double minimo;
        double maximo;
    };
    const std::vector<CampoReal> reais = {
        {"msReaisPorSegundoSimulado", &Configuracao::msReaisPorSegundoSimulado, limites::RELOGIO_MINIMO, limites::RELOGIO_MAXIMO},
        {"esperaMaximaPorVaga", &Configuracao::esperaMaximaPorVaga, 0.0, limites::DURACAO_MAXIMA},
        {"intervaloHeartbeat", &Configuracao::intervaloHeartbeat, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"limiteDegradado", &Configuracao::limiteDegradado, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"timeoutOffline", &Configuracao::timeoutOffline, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"intervaloExportacao", &Configuracao::intervaloExportacao, limites::EXPORTACAO_MINIMA, limites::EXPORTACAO_MAXIMA},
    };
    for (const CampoReal& c : reais) {
        const auto aceita = [&](double valor) {
            Configuracao config;
            config.*(c.campo) = valor;
            return !validarConfiguracao(config).starts_with(c.nome);
        };
        v.verificar(aceita(c.minimo) && aceita(c.maximo) && !aceita(c.minimo - 0.0005) && !aceita(c.maximo * 1.001) &&
                        !aceita(NAO_E_NUMERO) && !aceita(INFINITO) && !aceita(-INFINITO),
                    c.nome + ": de " + textoDoNumero(c.minimo) + " a " + textoDoNumero(c.maximo));
    }

    struct CampoInteiro {
        std::string nome;
        int Configuracao::*campo;
        int maximo;
    };
    const std::vector<CampoInteiro> inteiros = {
        {"capacidadeDoSpool", &Configuracao::capacidadeDoSpool, limites::CAPACIDADE_MAXIMA},
        {"heartbeatsParaRecuperar", &Configuracao::heartbeatsParaRecuperar, limites::HEARTBEATS_MAXIMO},
        {"maximoDeEventosGuardados", &Configuracao::maximoDeEventosGuardados, limites::EVENTOS_GUARDADOS_MAXIMO},
    };
    for (const CampoInteiro& c : inteiros) {
        const auto aceita = [&](int valor) {
            Configuracao config;
            config.*(c.campo) = valor;
            return !validarConfiguracao(config).starts_with(c.nome);
        };
        v.verificar(aceita(1) && aceita(c.maximo) && !aceita(0) && !aceita(-1) && !aceita(c.maximo + 1),
                    c.nome + ": de 1 a " + std::to_string(c.maximo));
    }

    Configuracao semLimiteDeFalhas;
    semLimiteDeFalhas.limiteDeFalhas = -1;
    v.verificar(validarConfiguracao(semLimiteDeFalhas).empty(), "limiteDeFalhas negativo significa \"sem limite\"");

    Configuracao invalida;
    invalida.capacidadeDoSpool = 0;
    bool recusou = false;
    try {
        PrintFlow sistema(invalida);
    } catch (const std::invalid_argument&) {
        recusou = true;
    }
    v.verificar(recusou, "o sistema não chega a ser criado com uma configuração inválida");
}

template <typename Numero>
bool aceitaTexto(const std::string& texto) {
    Numero valor{};
    return lerNumero(texto, valor);
}

void validarLeituraDeNumeros(Verificacao& v) {
    v.passo("Números digitados na linha de comando e no terminal");
    const std::vector<std::string> inteirosInvalidos = {"",     " ",          "1.5",         "10abc", "abc", "1e3",
                                                        "0x10", "2147483648", "-2147483649", "--5",   "5 ",  " 5"};
    v.verificar(std::none_of(inteirosInvalidos.begin(), inteirosInvalidos.end(), aceitaTexto<int>),
                "inteiros: recusa frações, sobras, hexadecimal, espaços e estouro");
    v.verificar(aceitaTexto<int>("2147483647") && aceitaTexto<int>("-5") && aceitaTexto<int>("+5"),
                "inteiros: aceita 2147483647, -5 e +5");

    const std::vector<std::string> reaisInvalidos = {"",     " ",   "nan", "inf", "-inf", "1e999", "1.5abc",
                                                     "0x10", "1,5", " 1",  "1 ",  "--1",  ".",     "e5"};
    v.verificar(std::none_of(reaisInvalidos.begin(), reaisInvalidos.end(), aceitaTexto<double>),
                "reais: recusa NaN, infinito, estouro, sobras, hexadecimal e espaços");
    v.verificar(aceitaTexto<double>("1.5") && aceitaTexto<double>("1e3") && aceitaTexto<double>("-2"),
                "reais: aceita 1.5, 1e3 e -2 (a faixa é conferida depois)");
}

void validarPedidosEImpressoras(Verificacao& v) {
    v.passo("Pedidos, impressoras e carga");
    SistemaDeTeste sistema(configuracaoDeTeste(20.0), false);
    const std::string nomeLongo(limites::TAMANHO_DO_TEXTO + 1, 'a');
    const std::vector<PedidoDeImpressao> pedidosInvalidos = {
        {"a.pdf", 0},           {"a.pdf", limites::PAGINAS_POR_TRABALHO + 1},
        {"a.pdf", 1, -5.0},     {"a.pdf", 1, NAO_E_NUMERO},
        {"a.pdf", 1, INFINITO}, {"a.pdf", 1, limites::DURACAO_MAXIMA * 2},
        {nomeLongo, 1},         {"linha\nfalsa", 1},
    };
    for (const PedidoDeImpressao& pedido : pedidosInvalidos) sistema.criarProcesso("P", {{"valido.pdf", 1}, pedido});
    const std::vector<PedidoDeImpressao> pedidosDemais(limites::PEDIDOS_POR_PROCESSO + 1, {"a.pdf", 1});
    sistema.criarProcesso("P", pedidosDemais);
    v.verificar(sistema.foto().processos.empty(), "processos com pedidos inválidos são recusados antes de criar a thread");

    for (double velocidade : {0.0, -1.0, NAO_E_NUMERO, INFINITO, limites::VELOCIDADE_MAXIMA * 2}) {
        sistema.adicionarImpressora("X", velocidade);
    }
    v.verificar(sistema.foto().workers.empty(), "velocidade inválida é recusada e não cria um worker por engano");

    v.verificar(validarPedido({"a.pdf", limites::PAGINAS_POR_TRABALHO, limites::DURACAO_MAXIMA}).empty() &&
                    validarCarga(limites::CARGA_PROCESSOS, limites::CARGA_TRABALHOS, limites::CARGA_PAGINAS).empty(),
                "os valores exatamente no limite são aceitos");
    v.verificar(!validarCarga(0, 1, 1).empty() && !validarCarga(1, -1, 1).empty() &&
                    !validarCarga(1, 1, limites::CARGA_PAGINAS + 1).empty(),
                "carga fora dos limites é recusada");
}

void validarRelogio(Verificacao& v) {
    v.passo("Relógio: durações absurdas não causam comportamento indefinido");
    const Relogio relogio(100.0);
    const std::chrono::hours UM_ANO(24 * 365);
    v.verificar(relogio.paraDuracaoReal(2.0) == std::chrono::milliseconds(200), "2 s simulados = 200 ms reais");
    v.verificar(relogio.paraDuracaoReal(NAO_E_NUMERO).count() == 0 && relogio.paraDuracaoReal(-5.0).count() == 0,
                "NaN e valores negativos viram 0");
    v.verificar(relogio.paraDuracaoReal(1e300) == UM_ANO && relogio.paraDuracaoReal(INFINITO) == UM_ANO,
                "valores enormes param em 1 ano");
}

void validacaoDasEntradas(Verificacao& v) {
    validarCampos(v);
    validarLeituraDeNumeros(v);
    validarPedidosEImpressoras(v);
    validarRelogio(v);
}

// CENÁRIO 23 · Log e Prometheus (partes A a E abaixo)
// PROVA: erros de arquivo aparecem (não são engolidos) e a exportação de métricas nunca deixa um arquivo
// pela metade, mesmo com 8 threads exportando para o MESMO arquivo ao mesmo tempo.
// [SO: ATÔMICO] a exportação grava num arquivo TEMPORÁRIO e depois o RENOMEIA por cima do destino. O
// rename é atômico no sistema de arquivos: quem lê vê o arquivo antigo inteiro ou o novo inteiro.

// [C++] RAII: o construtor cria uma pasta temporária e o DESTRUTOR (~PastaTemporaria) a apaga quando o
//       objeto sai de escopo (≈ try-with-resources do Java / "using" do C#).
struct PastaTemporaria {
    PastaTemporaria() { arquivos::create_directories(caminho); }
    ~PastaTemporaria() {
        std::error_code ignorado;
        arquivos::remove_all(caminho, ignorado);
    }

    std::string arquivo(const std::string& nome) const { return (caminho / nome).string(); }

    bool semTemporarios() const {
        return std::none_of(arquivos::directory_iterator(caminho), arquivos::directory_iterator(),
                            [](const auto& item) { return item.path().extension() == ".tmp"; });
    }

    const arquivos::path caminho =
        arquivos::temp_directory_path() /
        ("printflow_teste_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
};

std::string lerArquivo(const std::string& caminho) {
    std::ifstream entrada(caminho);
    return {std::istreambuf_iterator<char>(entrada), std::istreambuf_iterator<char>()};
}

bool exportacaoCompleta(const std::string& caminho) {
    const std::string texto = lerArquivo(caminho);
    return texto.starts_with("# HELP printflow_jobs_received_total") && texto.ends_with('\n') &&
           texto.find("# TYPE printflow_printer_pages_printed_total counter\n") != std::string::npos;
}

void arquivosInvalidos(Verificacao& v, const PastaTemporaria& pasta) {
    v.passo("Parte A: log ou Prometheus numa pasta que não existe");
    Configuracao comLog = configuracaoDeTeste(20.0);
    Configuracao comPrometheus = configuracaoDeTeste(20.0);
    comLog.arquivoDeLog = pasta.arquivo("nao_existe/eventos.log");
    comPrometheus.arquivoPrometheus = pasta.arquivo("nao_existe/metricas.prom");
    for (const Configuracao& config : {comLog, comPrometheus}) {
        PrintFlow sistema(config);
        std::string motivo;
        try {
            sistema.iniciar();
        } catch (const std::runtime_error& erro) {
            motivo = erro.what();
        }
        v.verificar(!motivo.empty() && sistema.foto().eventos.empty(), "iniciar() falhou e nada foi iniciado: " + motivo);
    }
}

void logValido(Verificacao& v, const PastaTemporaria& pasta) {
    v.passo("Parte B: log válido");
    Configuracao config = configuracaoDeTeste(20.0);
    config.arquivoDeLog = pasta.arquivo("eventos.log");
    SistemaDeTeste sistema(config, false);
    sistema.adicionarWorker("worker-1");
    sistema.encerrar();
    const std::string texto = lerArquivo(config.arquivoDeLog);
    const auto linhas = static_cast<size_t>(std::count(texto.begin(), texto.end(), '\n'));
    v.verificar(linhas == sistema.foto(1000).eventos.size() &&
                    texto.find("encerrado: todas as threads terminaram") != std::string::npos,
                "todos os " + std::to_string(linhas) + " eventos foram gravados, um por linha");
}

// PARTE C: 8 threads × 25 exportações para o mesmo arquivo; ele termina completo e sem .tmp sobrando.
void exportacaoSegura(Verificacao& v, const PastaTemporaria& pasta) {
    v.passo("Parte C: exportação para o Prometheus");
    SistemaDeTeste sistema(configuracaoDeTeste(20.0), false);
    v.verificar(!sistema.exportarPrometheus(pasta.arquivo("nao_existe/m.prom")), "pasta inexistente: a exportação falha");

    const std::string ocupado = pasta.arquivo("destino_e_pasta");
    arquivos::create_directories(arquivos::path(ocupado) / "conteudo");
    v.verificar(!sistema.exportarPrometheus(ocupado) && arquivos::exists(arquivos::path(ocupado) / "conteudo"),
                "destino impossível de substituir: a exportação falha e nada é destruído");

    const std::string destino = pasta.arquivo("metricas.prom");
    std::atomic<int> falhas{0};
    emParalelo(8, [&](int) {
        for (int i = 0; i < 25; i++) {
            if (!sistema.exportarPrometheus(destino)) falhas++;
        }
    });
    v.verificar(falhas == 0 && exportacaoCompleta(destino),
                "8 threads exportaram 25 vezes cada para o MESMO arquivo, que ficou completo");
    v.verificar(pasta.semTemporarios(), "nenhum arquivo temporário ficou para trás");
}

// PARTE D: o teste "bloqueia" o destino (troca o arquivo por uma pasta de mesmo nome). A thread de
// exportação periódica falha, mas registra só a PRIMEIRA falha da sequência (não inunda o log); quando
// o bloqueio sai, volta a funcionar sozinha. [SO: TOLERÂNCIA A FALHAS]
void exportacaoPeriodica(Verificacao& v, const PastaTemporaria& pasta) {
    v.passo("Parte D: exportação periódica a cada 5 ms");
    Configuracao config = configuracaoDeTeste(5.0);
    config.arquivoPrometheus = pasta.arquivo("periodico.prom");
    config.intervaloExportacao = 0.005;
    SistemaDeTeste sistema(config, false);
    const auto falhasRegistradas = [&] { return contarMensagens(sistema, "falha ao exportar"); };

    const auto remover = [&] {
        std::error_code ignorado;
        return arquivos::remove(config.arquivoPrometheus, ignorado);
    };
    const bool bloqueou = esperarAte([&] {
        std::error_code ignorado;
        return remover() && arquivos::create_directory(config.arquivoPrometheus, ignorado);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const long long antes = falhasRegistradas();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    v.verificar(bloqueou && antes >= 1 && falhasRegistradas() == antes,
                "com o destino bloqueado, só a primeira falha da sequência vira evento");

    v.verificar(esperarAte(remover) && esperarAte([&] { return exportacaoCompleta(config.arquivoPrometheus); }),
                "quando o problema acaba, a exportação volta a funcionar");
    sistema.encerrar();
    v.verificar(pasta.semTemporarios(), "nenhum arquivo temporário ficou para trás");
}

// PARTE E: com intervalo enorme, só acontecem a exportação inicial e a FINAL (feita no encerramento),
// e a final já traz o resultado completo.
void ultimaExportacao(Verificacao& v, const PastaTemporaria& pasta) {
    v.passo("Parte E: exportação a cada 1000 s; só a inicial e a final acontecem");
    Configuracao config = configuracaoDeTeste(5.0);
    config.arquivoPrometheus = pasta.arquivo("final.prom");
    config.intervaloExportacao = 1000.0;
    SistemaDeTeste sistema(config, false);
    sistema.adicionarImpressora("A", 100.0);
    sistema.criarProcesso("P1", criarLote("doc", 20, 2));
    sistema.esperarConcluidos(20);
    const bool aindaInicial = lerArquivo(config.arquivoPrometheus).find("\nprintflow_jobs_completed_total 0\n") != std::string::npos;
    sistema.encerrar();
    const std::string texto = lerArquivo(config.arquivoPrometheus);
    v.verificar(aindaInicial && texto.find("\nprintflow_jobs_completed_total 20\n") != std::string::npos,
                "a exportação final, feita no encerramento, tem o resultado final (20 concluídos)");
}

void logEPrometheus(Verificacao& v) {
    const PastaTemporaria pasta;
    arquivosInvalidos(v, pasta);
    logValido(v, pasta);
    exportacaoSegura(v, pasta);
    exportacaoPeriodica(v, pasta);
    ultimaExportacao(v, pasta);
}

// CENÁRIO 24 · Ordem da fila e desempates
// PROVA: as regras de escolha, testadas isoladamente:
//   - FIFO: sai na ordem de chegada; SJF: sai o de MENOS páginas (empate -> quem chegou antes);
//   - um trabalho interrompido volta para a fila na posição da sua CHEGADA (pelo id), ou seja, na frente
//     dos que chegaram depois dele;
//   - impressora: a mais rápida; empate -> a de menor id. escolherImpressora devolve a POSIÇÃO (índice)
//     na lista, por isso "== 1" significa "o 2º item da lista".
// [SO: ESCALONAMENTO]
void ordemEDesempates(Verificacao& v) {
    v.passo("Qual trabalho sai primeiro (páginas, por ordem de chegada: J1=5  J2=3  J3=8  J4=3  J5=5)");
    const auto ordemDeSaida = [](PoliticaEscalonamento politica) {
        BancadaDoSpooler bancada(10);
        for (int paginas : {5, 3, 8, 3, 5}) bancada.enviar(paginas);
        std::vector<int> ids;
        for (int i = 0; i < 5; i++) ids.push_back(bancada.retirar(politica).id);
        return ids;
    };
    v.verificar(ordemDeSaida(PoliticaEscalonamento::FIFO) == std::vector<int>{1, 2, 3, 4, 5},
                "FIFO: J1 J2 J3 J4 J5 (as páginas não importam)");
    v.verificar(ordemDeSaida(PoliticaEscalonamento::SJF_EXPERIMENTAL) == std::vector<int>{2, 4, 1, 5, 3},
                "SJF: J2 J4 J1 J5 J3 (nos empates, quem chegou primeiro)");

    BancadaDoSpooler bancada(10);
    for (int i = 0; i < 3; i++) bancada.enviar();
    bancada.spooler.devolverTrabalho(bancada.retirar(), MotivoInterrupcao::REMOCAO_DA_IMPRESSORA);
    v.verificar(bancada.retirar().id == 1, "J1 foi interrompido e voltou para a frente de J2 e J3, que chegaram depois");

    v.passo("Qual impressora recebe o trabalho");
    v.verificar(Escalonador::escolherImpressora({{3, 2.0}, {1, 2.0}, {2, 1.0}}) == 1,
                "empate de velocidade: a de menor id, mesmo fora de ordem na lista");
    v.verificar(Escalonador::escolherImpressora({{1, 1.0}, {2, 4.0}, {3, 4.0}}) == 1,
                "a mais rápida vence; entre as duas mais rápidas, a de menor id");
}
}

// O catálogo destes cenários (17 a 24), no mesmo formato de cenariosBasicos().
std::vector<Cenario> cenariosDeRobustez() {
    return {
        {17, "Encerramento com spool cheio", "produtores bloqueados, corte atômico do encerramento", encerramentoComSpoolCheio},
        {18, "Encerramento sob carga", "tudo ao mesmo tempo, sem perda nem duplicação", encerramentoSobCarga},
        {19, "Ciclo de vida das threads", "remoção x encerramento, encerrar() simultâneo", cicloDeVidaDasThreads},
        {20, "Falhas e remoções concorrentes", "falha não se perde, conclusão x remoção", falhasERemocoesConcorrentes},
        {21, "Vagas e reenvios da DLQ", "reenvio simultâneo, spool cheio, vagas exatas", vagasEReenvios},
        {22, "Validação das entradas", "limites, NaN, infinito, estouro e frações", validacaoDasEntradas},
        {23, "Log e Prometheus", "substituição segura do arquivo e erros visíveis", logEPrometheus},
        {24, "Ordem da fila e desempates", "FIFO, SJF, volta à frente, escolha da impressora", ordemEDesempates},
    };
}
}
