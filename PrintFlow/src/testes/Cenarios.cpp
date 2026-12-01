#include "testes/Cenarios.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "interface/LeituraDeNumeros.hpp"
#include "interface/Painel.hpp"
#include "nucleo/Escalonador.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/GerenciadorImpressoras.hpp"
#include "nucleo/PrintFlow.hpp"
#include "nucleo/Validacao.hpp"
#include "simulacao/SimulacaoDeterministica.hpp"

// =============================================================================
// Acesso dos testes ao interior do Spooler ('friend' declarado em Spooler.hpp).
// É o único código do projeto que pode ligar o gancho de teste, e só no objeto
// recebido: os outros Spoolers do programa continuam sem gancho.
// =============================================================================
struct AcessoDeTesteDoSpooler {
    using Ponto = Spooler::PontoDeTeste;

    struct Contagem {
        int registrados = 0;  // produtores em esperarVaga()
        int emitidos = 0;     // sinais do encerramento
        int baixas = 0;       // permissões que não voltam ao semáforo
    };

    // Chame ANTES de outra thread usar o spooler (o gancho não tem trava).
    static void definirGancho(Spooler& spooler, std::function<void(Ponto)> gancho) {
        spooler.ganchoDeTeste = std::move(gancho);
    }
    static bool temGancho(const Spooler& spooler) { return static_cast<bool>(spooler.ganchoDeTeste); }

    static Contagem contar(const Spooler& spooler) {
        std::lock_guard<std::mutex> trava(spooler.mutexFila);
        return {spooler.produtoresAguardandoVaga, spooler.sinaisEmitidos, spooler.permissoesBaixadas};
    }

    // Valor REAL do semáforo 'vagas': pega todas as permissões, conta e devolve.
    // Só é exato se nenhuma outra thread estiver usando o semáforo naquele instante.
    static int medirVagas(Spooler& spooler) {
        int livres = 0;
        while (spooler.vagas.try_acquire_for(std::chrono::milliseconds(1))) livres++;
        if (livres > 0) spooler.vagas.release(livres);
        return livres;
    }
};

namespace cenarios {

namespace {

using painel::cor;
namespace cores = painel::cores;

// =============================================================================
// Ferramentas dos testes
// =============================================================================
class Verificacao {
public:
    void passo(const std::string& texto) { painel::imprimirLinha("\n " + cor(cores::CIANO, "▸ " + texto)); }
    void info(const std::string& texto) { painel::imprimirLinha("     " + cor(cores::CINZA, texto)); }
    void verificar(bool condicao, const std::string& descricao) {
        total++;
        if (condicao) aprovadas++;
        painel::imprimirLinha("   " + (condicao ? cor(cores::VERDE, "✔ ") : cor(cores::VERMELHO, "✘ ")) + descricao);
    }
    bool passou() const { return total > 0 && aprovadas == total; }

    int total = 0;
    int aprovadas = 0;
};

// Relógio rápido e heartbeat curto para os testes não demorarem.
Configuracao configuracaoDeTeste(double msPorSegundoSimulado) {
    Configuracao config;
    config.msReaisPorSegundoSimulado = msPorSegundoSimulado;
    config.capacidadeDoSpool = 100;
    config.esperaMaximaPorVaga = 60.0;
    config.limiteDeFalhas = 3;
    config.intervaloHeartbeat = 0.5;
    config.limiteDegradado = 1.2;
    config.timeoutOffline = 3.0;
    config.heartbeatsParaRecuperar = 2;
    return config;
}

// Mostra os eventos do sistema de teste ao vivo (Observer do Monitoramento).
void mostrarEventos(PrintFlow& sistema) {
    sistema.monitoramento().definirOuvinte([](const Evento& evento) {
        painel::imprimirLinha("     " + painel::formatarEvento(evento));
    });
}

// Espera uma condição ficar verdadeira (com limite de tempo REAL).
// Isto é código de TESTE: o teste "olha" o sistema de tempos em tempos.
// O sistema em si nunca faz espera ativa.
bool esperarAte(const std::function<bool()>& condicao, double limiteEmSegundosReais = 15.0) {
    auto prazo = std::chrono::steady_clock::now() + std::chrono::duration<double>(limiteEmSegundosReais);
    while (std::chrono::steady_clock::now() < prazo) {
        if (condicao()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return condicao();
}

bool proximo(double medido, double esperado, double tolerancia) {
    return std::fabs(medido - esperado) <= tolerancia;
}

const FotoImpressora* acharImpressora(const FotoSistema& foto, int id) {
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            if (impressora.id == id) return &impressora;
        }
    }
    return nullptr;
}

const FotoWorker* acharWorker(const FotoSistema& foto, int id) {
    for (const FotoWorker& worker : foto.workers) {
        if (worker.id == id) return &worker;
    }
    return nullptr;
}

const FotoProcesso* acharProcesso(const FotoSistema& foto, const std::string& nome) {
    for (const FotoProcesso& processo : foto.processos) {
        if (processo.nome == nome) return &processo;
    }
    return nullptr;
}

const TrabalhoImpressao* acharPorArquivo(const std::vector<TrabalhoImpressao>& lista, const std::string& arquivo) {
    for (const TrabalhoImpressao& trabalho : lista) {
        if (trabalho.nomeArquivo == arquivo) return &trabalho;
    }
    return nullptr;
}

long long contagem(const FotoSistema& foto, TipoEvento tipo) {
    auto item = foto.contagens.find(tipo);
    return item == foto.contagens.end() ? 0 : item->second;
}

void imprimirTabela(const std::vector<TrabalhoImpressao>& trabalhos, const ResumoDeTempos& resumo) {
    std::ostringstream tabela;
    painel::desenharTabelaDeTempos(tabela, trabalhos, resumo);
    painel::imprimirLinha(tabela.str());
}

// Dados do exemplo do checkpoint (página 2 do PDF).
const std::vector<EntradaDeTrabalho> ENTRADAS_DO_CHECKPOINT = {
    {"J1", 30, 0.0}, {"J2", 2, 0.0}, {"J3", 60, 0.0}, {"J4", 4, 0.0}, {"J5", 12, 0.0}};

struct CasoDoCheckpoint {
    std::string nome;
    std::vector<ImpressoraSimulada> impressoras;
    double esperaMedia;
    double retornoMedio;
    double tempoTotal;
};

const std::vector<CasoDoCheckpoint> CASOS_DO_CHECKPOINT = {
    {"Cenário A: impressora A (2 pág/s)", {{"A", 2.0}}, 25.0, 35.8, 54.0},
    {"Cenário B: A (2 pág/s) e B (1 pág/s)", {{"A", 2.0}, {"B", 1.0}}, 6.8, 23.8, 62.0},
};

// =============================================================================
// 1 — Impressão normal
// =============================================================================
void cenario01(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(50.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Impressora A (2 pág/s); o processo P1 envia 'relatorio.pdf' com 10 páginas");
    sistema.adicionarImpressora("A", 2.0);
    sistema.criarProcesso("P1", {{"relatorio.pdf", 10}});
    bool terminou = sistema.spooler().aguardarConcluidos(1, 60.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    v.verificar(terminou && foto.spooler.concluidos.size() == 1, "o trabalho foi concluído");
    if (foto.spooler.concluidos.empty()) return;
    const TrabalhoImpressao& t = foto.spooler.concluidos.front();
    v.verificar(t.estado == EstadoTrabalho::CONCLUIDO && t.paginasRestantes == 0,
                "ciclo PRONTO -> IMPRIMINDO -> CONCLUIDO com 0 páginas restantes");
    v.verificar(t.impressora == "A", "foi impresso pela impressora A");
    v.verificar(proximo(t.tempoDeEspera(), 0.0, 0.5),
                "espera ≈ 0 s, pois a impressora estava livre (medido: " + segundos(t.tempoDeEspera()) + ")");
    v.verificar(proximo(t.tempoDeRetorno(), 5.0, 0.5),
                "retorno ≈ 5 s = 10 pág ÷ 2 pág/s (medido: " + decimal(t.tempoDeRetorno(), 2) + " s)");
    v.verificar(foto.paginasImpressas == 10, "10 páginas confirmadas no total");
}

// =============================================================================
// 2 — Múltiplos processos
// =============================================================================
void cenario02(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("1 impressora (4 pág/s); 4 processos (threads) enviam 3 trabalhos cada, AO MESMO TEMPO");
    sistema.adicionarImpressora("Unica", 4.0);
    for (int p = 1; p <= 4; p++) {
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= 3; k++) {
            pedidos.push_back({"P" + std::to_string(p) + "_doc" + std::to_string(k) + ".pdf", 2});
        }
        sistema.criarProcesso("P" + std::to_string(p), pedidos);
    }
    bool terminou = sistema.spooler().aguardarConcluidos(12, 300.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    const auto& concluidos = foto.spooler.concluidos;
    v.verificar(terminou && concluidos.size() == 12 && foto.spooler.fila.empty(),
                "os 12 trabalhos foram concluídos e a fila terminou vazia (nenhum perdido)");
    std::set<int> ids;
    for (const TrabalhoImpressao& t : concluidos) ids.insert(t.id);
    v.verificar(ids.size() == 12 && *ids.begin() == 1 && *ids.rbegin() == 12,
                "cada trabalho recebeu um id único (1 a 12), mesmo com 4 produtores disputando a fila");
    bool fifo = true;
    for (size_t i = 0; i < concluidos.size(); i++) {
        if (concluidos[i].id != static_cast<int>(i) + 1) fifo = false;
    }
    v.verificar(fifo, "FIFO: com uma impressora, a ordem de conclusão é igual à ordem de chegada");
    bool todosEnviaram = foto.processos.size() == 4 &&
                         std::all_of(foto.processos.begin(), foto.processos.end(),
                                     [](const FotoProcesso& p) { return p.enviados == 3; });
    v.verificar(todosEnviaram, "cada processo teve seus 3 trabalhos aceitos pelo spool");
}

// =============================================================================
// 3 — Múltiplas impressoras
// =============================================================================
void cenario03(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("3 impressoras de 2 pág/s consomem a MESMA fila; P1 envia 9 trabalhos de 4 páginas");
    sistema.adicionarImpressora("A", 2.0);
    sistema.adicionarImpressora("B", 2.0);
    sistema.adicionarImpressora("C", 2.0);
    std::vector<PedidoDeImpressao> pedidos;
    for (int k = 1; k <= 9; k++) pedidos.push_back({"lote_" + std::to_string(k) + ".pdf", 4});
    sistema.criarProcesso("P1", pedidos);
    bool terminou = sistema.spooler().aguardarConcluidos(9, 300.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    v.verificar(terminou && foto.spooler.concluidos.size() == 9, "os 9 trabalhos foram concluídos");
    int somaPaginasPorImpressora = 0;
    bool todasTrabalharam = true;
    std::string distribuicao;
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            somaPaginasPorImpressora += impressora.paginasImpressas;
            if (impressora.trabalhosConcluidos == 0) todasTrabalharam = false;
            distribuicao += impressora.nome + ": " + std::to_string(impressora.trabalhosConcluidos) + " trabalho(s)  ";
        }
    }
    v.info("distribuição -> " + distribuicao);
    v.verificar(todasTrabalharam, "as três impressoras receberam trabalho da fila compartilhada");
    v.verificar(somaPaginasPorImpressora == 36 && foto.paginasImpressas == 36,
                "36 páginas no total: nenhum trabalho foi impresso por duas impressoras");
}

// =============================================================================
// 4 — Impressora mais rápida
// =============================================================================
void cenario04(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("'Lenta' (1 pág/s) cadastrada ANTES de 'Rapida' (4 pág/s); as duas livres; chega 1 trabalho");
    sistema.adicionarImpressora("Lenta", 1.0);
    sistema.adicionarImpressora("Rapida", 4.0);
    sistema.criarProcesso("P1", {{"unico.pdf", 8}});
    sistema.spooler().aguardarConcluidos(1, 100.0);
    FotoSistema foto1 = sistema.foto(0);
    const TrabalhoImpressao* unico = acharPorArquivo(foto1.spooler.concluidos, "unico.pdf");
    v.verificar(unico != nullptr && unico->impressora == "Rapida",
                "com duas livres, a MAIS RÁPIDA pegou o trabalho (mesmo tendo sido cadastrada depois)");

    v.passo("Agora chegam 'grande.pdf' (40 pág) e logo depois 'pequeno.pdf' (2 pág)");
    sistema.criarProcesso("P2", {{"grande.pdf", 40}, {"pequeno.pdf", 2}});
    sistema.spooler().aguardarConcluidos(3, 200.0);
    FotoSistema foto2 = sistema.foto(0);
    sistema.encerrar();

    const TrabalhoImpressao* grande = acharPorArquivo(foto2.spooler.concluidos, "grande.pdf");
    const TrabalhoImpressao* pequeno = acharPorArquivo(foto2.spooler.concluidos, "pequeno.pdf");
    v.verificar(grande != nullptr && grande->impressora == "Rapida",
                "o 1º da fila (grande) foi para a mais rápida");
    v.verificar(pequeno != nullptr && pequeno->impressora == "Lenta",
                "o 2º da fila (pequeno) foi para a que sobrou");
    v.verificar(grande != nullptr && pequeno != nullptr && grande->inicio <= pequeno->inicio,
                "FIFO preservado: o pequeno NÃO foi despachado antes do grande");
    if (grande != nullptr && pequeno != nullptr) {
        v.info("o pequeno TERMINOU em t=" + decimal(pequeno->fim) + "s e o grande em t=" + decimal(grande->fim) +
               "s: terminar antes não quebra FIFO, porque FIFO é a ordem de DESPACHO");
    }
}

// =============================================================================
// 5 — Adicionar impressora com o sistema rodando
// =============================================================================
void cenario05(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Só a impressora A (1 pág/s); P1 envia 6 trabalhos de 4 páginas");
    sistema.adicionarImpressora("A", 1.0);
    std::vector<PedidoDeImpressao> pedidos;
    for (int k = 1; k <= 6; k++) pedidos.push_back({"doc_" + std::to_string(k) + ".pdf", 4});
    sistema.criarProcesso("P1", pedidos);
    sistema.relogio().dormir(3.0);

    v.passo("Com a simulação rodando, adiciona a impressora B (2 pág/s)");
    int idB = sistema.adicionarImpressora("B", 2.0);
    bool terminou = sistema.spooler().aguardarConcluidos(6, 300.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    const FotoImpressora* b = acharImpressora(foto, idB);
    v.verificar(idB > 0, "a impressora B foi registrada sem parar o sistema");
    v.verificar(b != nullptr && b->trabalhosConcluidos >= 1,
                "B entrou DISPONIVEL e já pegou trabalho da fila (" +
                    std::to_string(b ? b->trabalhosConcluidos : 0) + " concluído(s))");
    v.verificar(terminou && foto.spooler.concluidos.size() == 6, "os 6 trabalhos foram concluídos");
}

// =============================================================================
// 6 — Remover impressora livre
// =============================================================================
void cenario06(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Impressoras A e B, ambas livres; remove B");
    sistema.adicionarImpressora("A", 2.0);
    int idB = sistema.adicionarImpressora("B", 2.0);
    bool removeu = sistema.removerImpressora(idB, false);
    FotoSistema foto = sistema.foto(0);
    int impressoras = 0;
    for (const FotoWorker& w : foto.workers) impressoras += static_cast<int>(w.impressoras.size());

    v.verificar(removeu, "remoção aceita (a thread de B terminou e o objeto foi destruído com segurança)");
    v.verificar(impressoras == 1 && acharImpressora(foto, idB) == nullptr, "B saiu da lista; só A continua");
    v.verificar(contagem(foto, TipoEvento::TRABALHO_INTERROMPIDO) == 0 && foto.spooler.fila.empty(),
                "nenhum trabalho foi afetado (não houve interrupção)");

    v.passo("O sistema continua funcionando com A");
    sistema.criarProcesso("P1", {{"depois.pdf", 4}});
    bool terminou = sistema.spooler().aguardarConcluidos(1, 100.0);
    FotoSistema depois = sistema.foto(0);
    sistema.encerrar();
    v.verificar(terminou && !depois.spooler.concluidos.empty() && depois.spooler.concluidos.front().impressora == "A",
                "o trabalho seguinte foi impresso normalmente pela A");
}

// =============================================================================
// 7 — Remover impressora ocupada (interrupção)
// =============================================================================
void cenario07(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Impressora A (1 pág/s) começa a imprimir 'tese.pdf' (10 páginas)");
    int idA = sistema.adicionarImpressora("A", 1.0);
    sistema.criarProcesso("P1", {{"tese.pdf", 10}});
    esperarAte([&] {
        FotoSistema f = sistema.foto(0);
        const FotoImpressora* a = acharImpressora(f, idA);
        return a != nullptr && a->trabalho.has_value();
    });
    sistema.relogio().dormir(4.5);

    v.passo("Remove A NO MEIO da impressão (remoção imediata = interrupção)");
    sistema.removerImpressora(idA, false);
    FotoSistema foto = sistema.foto(0);
    const TrabalhoImpressao* t = foto.spooler.fila.empty() ? nullptr : &foto.spooler.fila.front();
    int restantes = t ? t->paginasRestantes : -1;
    v.verificar(t != nullptr && t->estado == EstadoTrabalho::PRONTO, "o trabalho voltou para a fila como PRONTO");
    v.verificar(t != nullptr && t->interrupcoes == 1 && t->falhas == 0,
                "interrupção registrada, sem contar como falha (remoção é administrativa)");
    v.verificar(restantes > 0 && restantes < 10,
                "progresso preservado: A confirmou " + std::to_string(10 - restantes) + " páginas; faltam " +
                    std::to_string(restantes));

    v.passo("Adiciona a impressora B (2 pág/s) para continuar o trabalho");
    int idB = sistema.adicionarImpressora("B", 2.0);
    bool terminou = sistema.spooler().aguardarConcluidos(1, 100.0);
    FotoSistema fotoFinal =sistema.foto(0);
    sistema.encerrar();

    const FotoImpressora* b = acharImpressora(fotoFinal, idB);
    v.verificar(terminou && fotoFinal.spooler.concluidos.front().impressora == "B", "B concluiu o trabalho");
    v.verificar(b != nullptr && b->paginasImpressas == restantes,
                "B imprimiu SÓ as " + std::to_string(restantes) + " páginas que faltavam");
    v.verificar(fotoFinal.paginasImpressas == 10, "total de páginas confirmadas = 10 (nada perdido, nada repetido)");
}

// =============================================================================
// 8 — Todas as impressoras indisponíveis
// =============================================================================
void cenario08(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Um worker ONLINE, mas SEM nenhuma impressora; P1 envia 5 trabalhos");
    sistema.adicionarWorker("worker-1");
    std::vector<PedidoDeImpressao> pedidos;
    for (int k = 1; k <= 5; k++) pedidos.push_back({"espera_" + std::to_string(k) + ".pdf", 3});
    sistema.criarProcesso("P1", pedidos);
    sistema.relogio().dormir(3.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    bool todosProntos = std::all_of(foto.spooler.fila.begin(), foto.spooler.fila.end(),
                                    [](const TrabalhoImpressao& t) { return t.estado == EstadoTrabalho::PRONTO; });
    v.verificar(foto.spooler.fila.size() == 5 && todosProntos, "os 5 trabalhos continuam na fila como PRONTO");
    v.verificar(foto.spooler.concluidos.empty() && foto.spooler.ocupacao == 5,
                "nenhum foi concluído e nenhum se perdeu (ocupação do spool = 5)");
    v.info("o Escalonador está DORMINDO na variável de condição (sem busy waiting) até surgir uma impressora");
}

// =============================================================================
// 9 — Recuperação: a fila volta a andar
// =============================================================================
void cenario09(Verificacao& v) {
    PrintFlow sistema(configuracaoDeTeste(20.0));
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Sem impressoras; P1 envia 5 trabalhos, que ficam esperando");
    sistema.adicionarWorker("worker-1");
    std::vector<PedidoDeImpressao> pedidos;
    for (int k = 1; k <= 5; k++) pedidos.push_back({"retomar_" + std::to_string(k) + ".pdf", 3});
    sistema.criarProcesso("P1", pedidos);
    sistema.relogio().dormir(3.0);

    v.passo("Adiciona a impressora 'Nova' (4 pág/s): o escalonador acorda e a fila volta a andar");
    sistema.adicionarImpressora("Nova", 4.0);
    bool terminou = sistema.spooler().aguardarConcluidos(5, 200.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    v.verificar(terminou && foto.spooler.concluidos.size() == 5 && foto.spooler.fila.empty(),
                "os 5 trabalhos foram processados e a fila esvaziou");
    bool fifo = true;
    for (size_t i = 1; i < foto.spooler.concluidos.size(); i++) {
        if (foto.spooler.concluidos[i].id < foto.spooler.concluidos[i - 1].id) fifo = false;
    }
    v.verificar(fifo, "foram atendidos na ordem de chegada (FIFO)");
    if (!foto.spooler.concluidos.empty()) {
        v.info("o primeiro esperou " + segundos(foto.spooler.concluidos.front().tempoDeEspera()) +
               " na fila: espera longa, mas nenhum trabalho perdido");
    }
}

// =============================================================================
// 10 — Falha de Worker (heartbeat)
// =============================================================================
void cenario10(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    PrintFlow sistema(config);
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("worker-1 com A (1 pág/s) e worker-2 com B (1 pág/s); cada um imprime 12 páginas");
    v.info("heartbeat a cada " + segundos(config.intervaloHeartbeat) + "; DEGRADED após " +
           segundos(config.limiteDegradado) + " sem resposta; OFFLINE após " + segundos(config.timeoutOffline));
    int w1 = sistema.adicionarWorker("worker-1");
    int w2 = sistema.adicionarWorker("worker-2");
    int idA = sistema.adicionarImpressora("A", 1.0, w1);
    sistema.adicionarImpressora("B", 1.0, w2);
    sistema.criarProcesso("P1", {{"longo-1.pdf", 12}, {"longo-2.pdf", 12}});
    esperarAte([&] {
        FotoSistema f = sistema.foto(0);
        const FotoWorker* a = acharWorker(f, w1);
        const FotoWorker* b = acharWorker(f, w2);
        return a && b && a->trabalhosAtivos == 1 && b->trabalhosAtivos == 1;
    });
    sistema.relogio().dormir(3.0);

    v.passo("Simula a queda do worker-1 (ele para de mandar heartbeat)");
    sistema.simularFalhaDoWorker(w1);
    bool ficouOffline = esperarAte([&] {
        FotoSistema f = sistema.foto(0);
        const FotoWorker* w = acharWorker(f, w1);
        return w && w->estado == EstadoWorker::OFFLINE && acharPorArquivo(f.spooler.fila, "longo-1.pdf") != nullptr;
    });
    FotoSistema foto = sistema.foto(0);
    v.verificar(ficouOffline, "o verificador de saúde detectou a queda: worker-1 OFFLINE");
    v.verificar(contagem(foto, TipoEvento::WORKER_DEGRADADO) >= 1,
                "antes de OFFLINE ele passou por DEGRADED (a detecção usa timeout, não um único atraso)");
    const TrabalhoImpressao* devolvido = acharPorArquivo(foto.spooler.fila, "longo-1.pdf");
    v.verificar(devolvido != nullptr && devolvido->falhas == 1 && devolvido->paginasRestantes < 12,
                "o trabalho do worker-1 voltou para a fila com o progresso confirmado (falhas = 1, faltam " +
                    std::to_string(devolvido ? devolvido->paginasRestantes : -1) + ")");
    const FotoImpressora* a = acharImpressora(foto, idA);
    v.verificar(a != nullptr && a->estado == EstadoImpressora::COM_FALHA, "a impressora A ficou COM_FALHA");

    v.passo("O worker-1 volta a responder");
    sistema.recuperarWorker(w1);
    bool voltou = esperarAte([&] {
        FotoSistema f = sistema.foto(0);
        const FotoWorker* w = acharWorker(f, w1);
        return w && w->estado == EstadoWorker::ONLINE;
    });
    bool terminou = sistema.spooler().aguardarConcluidos(2, 300.0);
    FotoSistema fotoFinal =sistema.foto(0);
    sistema.encerrar();

    v.verificar(voltou && contagem(fotoFinal,TipoEvento::WORKER_RECUPERANDO) >= 1 &&
                    contagem(fotoFinal,TipoEvento::WORKER_RECUPERADO) >= 1,
                "worker-1 passou por RECOVERING e voltou a ONLINE");
    v.verificar(terminou && fotoFinal.spooler.concluidos.size() == 2, "os 2 trabalhos foram concluídos");
    v.verificar(fotoFinal.paginasImpressas == 24,
                "24 páginas confirmadas: o que foi 'impresso' sem comunicação NÃO foi contado");
}

// =============================================================================
// 11 — Sobrecarga (backpressure)
// =============================================================================
void cenario11(Verificacao& v) {
    {
        Configuracao config = configuracaoDeTeste(20.0);
        config.capacidadeDoSpool = 5;
        config.esperaMaximaPorVaga = 0.0;  // rejeita na hora
        PrintFlow sistema(config);
        mostrarEventos(sistema);
        sistema.iniciar();

        v.passo("Parte A: capacidade 5, política REJEITAR, sem impressoras; P1 tenta enviar 8 trabalhos");
        sistema.adicionarWorker("worker-1");
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= 8; k++) pedidos.push_back({"lote_" + std::to_string(k) + ".pdf", 2});
        sistema.criarProcesso("P1", pedidos);
        esperarAte([&] {
            FotoSistema f = sistema.foto(0);
            const FotoProcesso* p = acharProcesso(f, "P1");
            return p && p->estado == EstadoProcesso::ENCERRADO;
        });
        FotoSistema foto = sistema.foto(0);
        sistema.encerrar();

        const FotoProcesso* p = acharProcesso(foto, "P1");
        v.verificar(foto.spooler.fila.size() == 5, "o spool aceitou só 5 trabalhos (a capacidade)");
        v.verificar(p && p->rejeitados == 3 && contagem(foto, TipoEvento::TRABALHO_REJEITADO) == 3,
                    "3 rejeições controladas: registradas em evento, métrica e informadas ao processo");
        v.verificar(p && p->enviados + p->rejeitados == 8, "nenhum trabalho sumiu: 5 aceitos + 3 rejeitados = 8");
    }
    {
        Configuracao config = configuracaoDeTeste(20.0);
        config.capacidadeDoSpool = 3;
        config.esperaMaximaPorVaga = 60.0;  // o produtor espera
        PrintFlow sistema(config);
        mostrarEventos(sistema);
        sistema.iniciar();

        v.passo("Parte B: capacidade 3, política ESPERAR, 1 impressora (4 pág/s); P1 envia 8 trabalhos rápido");
        sistema.adicionarImpressora("A", 4.0);
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= 8; k++) pedidos.push_back({"rajada_" + std::to_string(k) + ".pdf", 4});
        sistema.criarProcesso("P1", pedidos);
        bool terminou = sistema.spooler().aguardarConcluidos(8, 300.0);
        FotoSistema foto = sistema.foto(0);
        sistema.encerrar();

        v.verificar(terminou && foto.spooler.concluidos.size() == 8 && contagem(foto, TipoEvento::TRABALHO_REJEITADO) == 0,
                    "os 8 foram aceitos e concluídos: o produtor ESPEROU vaga em vez de ser rejeitado");
        v.verificar(foto.spooler.picoDeOcupacao <= 3,
                    "o spool nunca passou da capacidade (pico de ocupação = " +
                        std::to_string(foto.spooler.picoDeOcupacao) + ")");
        v.verificar(contagem(foto, TipoEvento::FILA_CHEIA) >= 1,
                    "o produtor foi freado " + std::to_string(contagem(foto, TipoEvento::FILA_CHEIA)) +
                        " vez(es) pelo semáforo 'vagas' (backpressure)");
    }
}

// =============================================================================
// 12 — Dead Letter Queue
// =============================================================================
void cenario12(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.limiteDeFalhas = 3;
    PrintFlow sistema(config);
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Impressora 'Instavel' (2 pág/s); P1 envia 'contrato.pdf' (40 pág); limite de falhas = 3");
    int idA = sistema.adicionarImpressora("Instavel", 2.0);
    sistema.criarProcesso("P1", {{"contrato.pdf", 40}});

    auto impressoraOcupada = [&] {
        FotoSistema f = sistema.foto(0);
        const FotoImpressora* i = acharImpressora(f, idA);
        return i && i->trabalho.has_value();
    };
    auto falhaProcessada = [&] {
        FotoSistema f = sistema.foto(0);
        const FotoImpressora* i = acharImpressora(f, idA);
        return i && i->estado == EstadoImpressora::COM_FALHA && !i->trabalho.has_value() &&
               f.spooler.fila.size() + f.spooler.dlq.size() == 1;
    };

    for (int tentativa = 1; tentativa <= 3; tentativa++) {
        v.passo("Tentativa " + std::to_string(tentativa) + ": imprime ~1,5 s e sofre um atolamento de papel");
        esperarAte(impressoraOcupada);
        sistema.relogio().dormir(1.5);
        sistema.falharImpressora(idA);
        esperarAte(falhaProcessada);
        if (tentativa < 3) {
            FotoSistema f = sistema.foto(0);
            const TrabalhoImpressao* t = f.spooler.fila.empty() ? nullptr : &f.spooler.fila.front();
            v.verificar(t != nullptr && t->falhas == tentativa,
                        "voltou para a fila com falhas = " + std::to_string(tentativa) + " (abaixo do limite)");
            sistema.repararImpressora(idA);
        }
    }

    FotoSistema foto = sistema.foto(0);
    const TrabalhoImpressao* morto = foto.spooler.dlq.empty() ? nullptr : &foto.spooler.dlq.front();
    v.verificar(morto != nullptr && morto->estado == EstadoTrabalho::FALHOU && morto->falhas == 3,
                "na 3ª falha o trabalho foi para a DLQ (estado FALHOU)");
    if (morto != nullptr) v.info("motivo: " + morto->motivoDaFalha);
    v.verificar(morto != nullptr && !morto->motivoDaFalha.empty(), "o motivo da falha ficou registrado");
    v.verificar(morto != nullptr && morto->paginasImpressas() > 0,
                "progresso preservado na DLQ: " + std::to_string(morto ? morto->paginasImpressas() : 0) +
                    "/40 páginas confirmadas");
    v.verificar(foto.spooler.ocupacao == 0 && foto.spooler.fila.empty(),
                "a vaga do spool foi liberada e a fila ficou vazia");

    v.passo("Repara a impressora e reenvia MANUALMENTE o trabalho da DLQ");
    sistema.repararImpressora(idA);
    std::string erro;
    bool reenviou = sistema.reenviarDaDLQ(morto ? morto->id : 0, erro);
    v.verificar(reenviou, std::string("reenvio manual aceito") + (reenviou ? "" : " (erro: " + erro + ")"));
    bool terminou = sistema.spooler().aguardarConcluidos(1, 200.0);
    FotoSistema fotoFinal =sistema.foto(0);
    sistema.encerrar();
    v.verificar(terminou && fotoFinal.spooler.dlq.empty(), "o trabalho reenviado foi concluído e a DLQ esvaziou");
    v.verificar(fotoFinal.paginasImpressas == 40, "total de páginas confirmadas = 40 (as já impressas não se repetiram)");
}

// =============================================================================
// 13 — Concorrência (estresse)
// =============================================================================
void cenario13(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(5.0);
    config.capacidadeDoSpool = 200;
    PrintFlow sistema(config);  // sem log ao vivo: seriam centenas de linhas
    sistema.iniciar();

    v.passo("8 processos x 10 trabalhos (sementes fixas) e 4 impressoras em 2 workers, tudo ao mesmo tempo");
    int w1 = sistema.adicionarWorker("worker-1");
    int w2 = sistema.adicionarWorker("worker-2");
    sistema.adicionarImpressora("A1", 1.0, w1);
    int idA2 = sistema.adicionarImpressora("A2", 2.0, w1);
    int idB1 = sistema.adicionarImpressora("B1", 3.0, w2);
    sistema.adicionarImpressora("B2", 4.0, w2);

    std::mt19937 gerador(2026);  // semente fixa => sempre os mesmos trabalhos
    std::uniform_int_distribution<int> sorteioDePaginas(1, 6);
    std::uniform_real_distribution<double> sorteioDeIntervalo(0.0, 0.5);
    int somaDePaginas = 0;
    for (int p = 1; p <= 8; p++) {
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= 10; k++) {
            int paginas = sorteioDePaginas(gerador);
            somaDePaginas += paginas;
            pedidos.push_back({"p" + std::to_string(p) + "_arq" + std::to_string(k) + ".txt", paginas,
                               sorteioDeIntervalo(gerador)});
        }
        sistema.criarProcesso("P" + std::to_string(p), pedidos);
    }

    v.passo("Caos durante a execução: adiciona 'Extra', remove A2 (imediata), falha e repara B1");
    sistema.relogio().dormir(3.0);
    sistema.adicionarImpressora("Extra", 5.0, w2);
    sistema.relogio().dormir(2.0);
    sistema.removerImpressora(idA2, false);
    sistema.relogio().dormir(2.0);
    sistema.falharImpressora(idB1);
    sistema.relogio().dormir(1.0);
    sistema.repararImpressora(idB1);

    bool terminou = sistema.spooler().aguardarConcluidos(80, 4000.0);
    FotoSistema foto = sistema.foto(0);
    sistema.encerrar();

    std::set<int> ids;
    for (const TrabalhoImpressao& t : foto.spooler.concluidos) ids.insert(t.id);
    v.verificar(terminou && foto.spooler.concluidos.size() == 80,
                "80/80 concluídos antes do limite de tempo: nenhum travamento (deadlock)");
    v.verificar(ids.size() == 80, "nenhum trabalho concluído duas vezes (80 ids únicos)");
    v.verificar(foto.paginasImpressas == somaDePaginas,
                "páginas confirmadas = soma das páginas pedidas (" + std::to_string(somaDePaginas) +
                    "): nada perdido, nada repetido");
    v.verificar(foto.spooler.fila.empty() && foto.spooler.ocupacao == 0 && foto.spooler.dlq.empty(),
                "fila e spool vazios no final");
    v.info("interrupções durante o caos: " + std::to_string(contagem(foto, TipoEvento::TRABALHO_INTERROMPIDO)) +
           " · threads envolvidas: 8 processos + 5 impressoras + escalonador + verificador de saúde");
}

// =============================================================================
// 14 — Encerramento seguro
// =============================================================================
void cenario14(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 3;
    config.esperaMaximaPorVaga = 1000.0;  // sem o encerramento, o produtor ficaria preso ~20 s
    PrintFlow sistema(config);
    mostrarEventos(sistema);
    sistema.iniciar();

    v.passo("Monta threads BLOQUEADAS de vários jeitos ao mesmo tempo:");
    v.info("P1 preso no semáforo 'vagas' (spool cheio) · P2 dormindo entre envios · A imprimindo");
    v.info("B COM_FALHA · escalonador esperando impressora livre · verificador de saúde dormindo");
    int idA = sistema.adicionarImpressora("A", 1.0);
    int idB = sistema.adicionarImpressora("B", 1.0);
    sistema.falharImpressora(idB);
    std::vector<PedidoDeImpressao> pedidos;
    for (int k = 1; k <= 10; k++) pedidos.push_back({"enorme_" + std::to_string(k) + ".pdf", 50});
    sistema.criarProcesso("P1", pedidos);
    sistema.criarProcesso("P2", {{"depois.pdf", 5, 1000.0}});
    esperarAte([&] {
        FotoSistema f = sistema.foto(0);
        const FotoImpressora* a = acharImpressora(f, idA);
        return f.spooler.ocupacao == 3 && a && a->trabalho.has_value();
    });
    sistema.relogio().dormir(2.0);

    v.passo("Chama encerrar() e mede quanto tempo leva");
    auto inicio = std::chrono::steady_clock::now();
    sistema.encerrar();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
    FotoSistema foto = sistema.foto(0);

    v.verificar(ms < 3000.0, "encerrar() terminou em " + decimal(ms, 0) +
                                 " ms: todas as threads acordaram e fizeram join (nenhuma presa)");
    const FotoProcesso* p1 = acharProcesso(foto, "P1");
    const FotoProcesso* p2 = acharProcesso(foto, "P2");
    v.verificar(p1 && p1->estado == EstadoProcesso::ENCERRADO, "P1 (preso esperando vaga) foi liberado");
    v.verificar(p2 && p2->estado == EstadoProcesso::ENCERRADO, "P2 (dormindo entre envios) foi liberado");
    long long aceitos = contagem(foto, TipoEvento::TRABALHO_RECEBIDO);
    size_t guardados = foto.spooler.fila.size() + foto.spooler.concluidos.size() + foto.spooler.dlq.size();
    v.verificar(aceitos == static_cast<long long>(guardados),
                "nenhum trabalho aceito se perdeu: " + std::to_string(aceitos) + " aceitos = " +
                    std::to_string(foto.spooler.fila.size()) + " na fila + " +
                    std::to_string(foto.spooler.concluidos.size()) + " concluídos");
    const TrabalhoImpressao* retomado = nullptr;
    for (const TrabalhoImpressao& t : foto.spooler.fila) {
        if (t.interrupcoes > 0) retomado = &t;
    }
    v.verificar(retomado != nullptr && retomado->paginasRestantes < 50,
                "o trabalho que estava imprimindo voltou para a fila com o progresso (faltam " +
                    std::to_string(retomado ? retomado->paginasRestantes : -1) + "/50)");
}

// =============================================================================
// 15 — Validação do checkpoint (determinística, sem threads)
// =============================================================================
void cenario15(Verificacao& v) {
    v.info("Simulação de eventos discretos: o relógio salta de evento em evento, sem threads.");
    v.info("Usa as MESMAS regras do Escalonador (FIFO + impressora mais rápida) e as mesmas fórmulas.");
    for (const CasoDoCheckpoint& caso : CASOS_DO_CHECKPOINT) {
        v.passo(caso.nome + " · FIFO · os 5 trabalhos chegam juntos em t = 0");
        ResultadoDaSimulacao r = simularDeterministico(ENTRADAS_DO_CHECKPOINT, caso.impressoras,
                                                       PoliticaEscalonamento::FIFO);
        imprimirTabela(r.trabalhos, r.resumo);
        v.verificar(proximo(r.resumo.esperaMedia, caso.esperaMedia, 1e-9),
                    "espera média = " + decimal(caso.esperaMedia) + " s (igual ao checkpoint)");
        v.verificar(proximo(r.resumo.retornoMedio, caso.retornoMedio, 1e-9),
                    "retorno médio = " + decimal(caso.retornoMedio) + " s (igual ao checkpoint)");
        v.verificar(proximo(r.resumo.tempoTotal, caso.tempoTotal, 1e-9),
                    "tempo total = " + decimal(caso.tempoTotal, 0) + " s (igual ao checkpoint)");
    }

    ResultadoDaSimulacao b = simularDeterministico(ENTRADAS_DO_CHECKPOINT, CASOS_DO_CHECKPOINT[1].impressoras,
                                                   PoliticaEscalonamento::FIFO);
    const std::string esperado[] = {"A", "B", "B", "A", "A"};  // impressora de J1..J5
    bool atribuicaoCerta = b.trabalhos.size() == 5;
    for (const TrabalhoImpressao& t : b.trabalhos) {
        if (t.id < 1 || t.id > 5 || t.impressora != esperado[t.id - 1]) atribuicaoCerta = false;
    }
    v.verificar(atribuicaoCerta, "no cenário B: J1→A, J2→B, J3→B (em t=2), J4→A (em t=15), J5→A (em t=17)");

    v.passo("Só para comparar (NÃO é requisito): as mesmas entradas com SJF experimental");
    for (const CasoDoCheckpoint& caso : CASOS_DO_CHECKPOINT) {
        ResultadoDaSimulacao sjf = simularDeterministico(ENTRADAS_DO_CHECKPOINT, caso.impressoras,
                                                         PoliticaEscalonamento::SJF_EXPERIMENTAL);
        v.info(caso.nome + " com SJF -> espera média " + segundos(sjf.resumo.esperaMedia) + ", retorno médio " +
               segundos(sjf.resumo.retornoMedio) + ", tempo total " + segundos(sjf.resumo.tempoTotal));
    }
    v.info("SJF reduz a espera média, mas um trabalho grande pode esperar para sempre se sempre chegarem");
    v.info("trabalhos pequenos (starvation). Por isso o checkpoint usa FIFO.");
}

// =============================================================================
// 16 — Validação do checkpoint com threads reais
// =============================================================================
void cenario16(Verificacao& v) {
    const double toleranciaMedias = 1.0;  // segundos simulados
    const double toleranciaTotal = 2.0;
    v.info("Agora com o sistema de verdade: threads, semáforos e relógio acelerado (1 s = 50 ms).");
    v.info("Tolerância: ±" + decimal(toleranciaMedias) + " s nas médias e ±" + decimal(toleranciaTotal) +
           " s no total (atrasos do escalonador do SO).");

    for (size_t indice = 0; indice < CASOS_DO_CHECKPOINT.size(); indice++) {
        const CasoDoCheckpoint& caso = CASOS_DO_CHECKPOINT[indice];
        v.passo(caso.nome + " · threads reais");
        PrintFlow sistema(configuracaoDeTeste(50.0));
        mostrarEventos(sistema);
        sistema.iniciar();
        // As impressoras são cadastradas ANTES de os trabalhos chegarem (ambas livres em t=0).
        for (const ImpressoraSimulada& impressora : caso.impressoras) {
            sistema.adicionarImpressora(impressora.nome, impressora.velocidade);
        }
        std::vector<PedidoDeImpressao> pedidos;
        for (const EntradaDeTrabalho& entrada : ENTRADAS_DO_CHECKPOINT) pedidos.push_back({entrada.arquivo, entrada.paginas});
        sistema.criarProcesso("Checkpoint", pedidos);
        bool terminou = sistema.spooler().aguardarConcluidos(5, 500.0);
        FotoSistema foto = sistema.foto(0);
        sistema.encerrar();

        std::vector<TrabalhoImpressao> trabalhos = foto.spooler.concluidos;
        std::sort(trabalhos.begin(), trabalhos.end(),
                  [](const TrabalhoImpressao& a, const TrabalhoImpressao& b) { return a.id < b.id; });
        ResumoDeTempos r = calcularResumo(trabalhos);
        imprimirTabela(trabalhos, r);

        v.verificar(terminou && trabalhos.size() == 5, "os 5 trabalhos foram concluídos");
        v.verificar(proximo(r.esperaMedia, caso.esperaMedia, toleranciaMedias),
                    "espera média " + decimal(r.esperaMedia, 2) + " s ≈ " + decimal(caso.esperaMedia) +
                        " s (diferença " + decimal(std::fabs(r.esperaMedia - caso.esperaMedia), 2) + " s)");
        v.verificar(proximo(r.retornoMedio, caso.retornoMedio, toleranciaMedias),
                    "retorno médio " + decimal(r.retornoMedio, 2) + " s ≈ " + decimal(caso.retornoMedio) +
                        " s (diferença " + decimal(std::fabs(r.retornoMedio - caso.retornoMedio), 2) + " s)");
        v.verificar(proximo(r.tempoTotal, caso.tempoTotal, toleranciaTotal),
                    "tempo total " + decimal(r.tempoTotal, 2) + " s ≈ " + decimal(caso.tempoTotal, 0) +
                        " s (diferença " + decimal(std::fabs(r.tempoTotal - caso.tempoTotal), 2) + " s)");
        if (indice == 1) {
            const std::string esperado[] = {"A", "B", "B", "A", "A"};
            bool certo = trabalhos.size() == 5;
            for (size_t i = 0; i < trabalhos.size() && i < 5; i++) {
                if (trabalhos[i].impressora != esperado[i]) certo = false;
            }
            v.verificar(certo, "mesma distribuição do checkpoint: J1→A, J2→B, J3→B, J4→A, J5→A");
        }
    }
    v.info("Por que não dá exatamente igual? O SO acorda cada thread alguns milissegundos depois do prazo.");
    v.info("O cenário 15 prova as regras com números exatos; este prova que as threads seguem as regras.");
}

// =============================================================================
// Ferramentas dos cenários 17 a 25 (concorrência controlada)
// =============================================================================
using Acesso = AcessoDeTesteDoSpooler;

// Limite de qualquer espera destes testes. Se for atingido, o cenário FALHA.
constexpr std::chrono::milliseconds PRAZO{10000};

// Um portão para parar threads num ponto exato. Enquanto está fechado, quem
// chama passar() para e espera o teste liberar. Toda pausa tem prazo: um erro
// no teste nunca deixa uma thread parada para sempre.
class Portao {
public:
    void fechar() {
        std::lock_guard<std::mutex> trava(mutex);
        fechado = true;
    }
    void abrir() {  // libera todas, inclusive as que ainda vão chegar
        std::lock_guard<std::mutex> trava(mutex);
        fechado = false;
        cv.notify_all();
    }
    void liberarUma() {
        std::lock_guard<std::mutex> trava(mutex);
        passes++;
        cv.notify_all();
    }
    void passar() {  // chamado pela thread que está sendo testada
        std::unique_lock<std::mutex> trava(mutex);
        if (!fechado) return;
        paradas++;
        cv.notify_all();
        if (cv.wait_for(trava, PRAZO, [this] { return !fechado || passes > 0; })) {
            if (fechado) passes--;
        }
        paradas--;
        cv.notify_all();
    }
    // Espera até exatamente 'quantas' threads estarem paradas aqui.
    bool esperarParadas(int quantas, std::chrono::milliseconds prazo = PRAZO) {
        std::unique_lock<std::mutex> trava(mutex);
        return cv.wait_for(trava, prazo, [&] { return paradas == quantas; });
    }

private:
    std::mutex mutex;
    std::condition_variable cv;
    bool fechado = false;
    int passes = 0;
    int paradas = 0;
};

// Uma thread com prazo. O corpo deve capturar (por shared_ptr) tudo que usa: se
// a thread travar, ela é abandonada com os objetos ainda vivos. Assim o cenário
// falha com uma mensagem, em vez de travar a suíte ou usar memória liberada.
class Tarefa {
public:
    explicit Tarefa(std::function<void()> corpo) {
        std::packaged_task<void()> tarefa(std::move(corpo));
        resultado = tarefa.get_future();
        thread = std::thread(std::move(tarefa));
    }
    Tarefa(Tarefa&&) = default;
    Tarefa& operator=(Tarefa&&) = delete;
    ~Tarefa() {
        if (!thread.joinable()) return;
        if (terminou(PRAZO)) thread.join();
        else thread.detach();
    }
    bool terminou(std::chrono::milliseconds prazo) const {
        return resultado.wait_for(prazo) == std::future_status::ready;
    }
    // true = terminou no prazo. Uma exceção da thread é relançada aqui (o
    // cenário a mostra como falha).
    bool concluir(std::chrono::milliseconds prazo = PRAZO) {
        if (!thread.joinable()) return concluida;
        if (!terminou(prazo)) {
            thread.detach();
            return false;
        }
        thread.join();
        concluida = true;
        resultado.get();
        return true;
    }

private:
    std::future<void> resultado;
    std::thread thread;
    bool concluida = false;
};

// Todas dividem o MESMO prazo: mesmo que várias travem, o cenário falha logo.
bool concluirTodas(std::vector<Tarefa>& tarefas) {
    const auto limite = std::chrono::steady_clock::now() + PRAZO;
    bool todas = true;
    for (Tarefa& tarefa : tarefas) {
        const auto resta =
            std::chrono::duration_cast<std::chrono::milliseconds>(limite - std::chrono::steady_clock::now());
        todas = tarefa.concluir(std::max(resta, std::chrono::milliseconds(0))) && todas;
    }
    return todas;
}

// Um Spooler sozinho (sem escalonador nem impressoras), com um portão em cada
// ponto de teste. Sempre usado com std::shared_ptr (ver Tarefa).
struct BancadaDoSpooler {
    static Configuracao criarConfiguracao(int capacidade, double esperaMaxima) {
        Configuracao config = configuracaoDeTeste(20.0);
        config.capacidadeDoSpool = capacidade;
        config.esperaMaximaPorVaga = esperaMaxima;
        config.limiteDeFalhas = 1;  // a primeira falha já manda para a DLQ
        return config;
    }

    BancadaDoSpooler(int capacidade, double esperaMaxima)
        : config(criarConfiguracao(capacidade, esperaMaxima)),
          relogio(config.msReaisPorSegundoSimulado),
          monitor(relogio, 1000, true),
          spooler(config, relogio, monitor) {
        Acesso::definirGancho(spooler, [this](Acesso::Ponto ponto) {
            switch (ponto) {
                case Acesso::Ponto::ANTES_DE_RESERVAR: antesDeReservar.passar(); break;
                case Acesso::Ponto::VAGA_RESERVADA:    vagaReservada.passar(); break;
                case Acesso::Ponto::REGISTRADO:        registrado.passar(); break;
                case Acesso::Ponto::ESPERA_TERMINOU:   esperaTerminou.passar(); break;
                case Acesso::Ponto::PERMISSAO_OBTIDA:  permissaoObtida.passar(); break;
            }
        });
    }

    void abrirTodos() {
        for (Portao* portao : {&antesDeReservar, &vagaReservada, &registrado, &esperaTerminou,
                               &permissaoObtida, &filaCheia}) {
            portao->abrir();
        }
    }
    void ocuparVagas(int quantas) {
        for (int i = 1; i <= quantas; i++) {
            spooler.enviarTrabalho(0, "Inicial", "inicial_" + std::to_string(i) + ".pdf", 1);
        }
    }
    // Faz um trabalho passar pela fila, "falhar" e ir para a DLQ. Devolve o id.
    // Use com a fila vazia. A vaga dele volta para o spool.
    int criarNaDLQ() {
        std::optional<int> id = spooler.enviarTrabalho(0, "Inicial", "fragil.pdf", 5);
        std::optional<TrabalhoImpressao> trabalho =
            spooler.retirarProximoTrabalho(PoliticaEscalonamento::FIFO, "Teste");
        if (!id.has_value() || !trabalho.has_value() || trabalho->id != *id) {
            throw std::runtime_error("a preparação do teste falhou: não criou o trabalho da DLQ");
        }
        spooler.devolverTrabalho(std::move(*trabalho), MotivoInterrupcao::FALHA_DA_IMPRESSORA);
        return *id;
    }
    // Rejeições que informaram o motivo certo (encerramento).
    int rejeicoesPorEncerramento() const {
        int total = 0;
        for (const Evento& evento : monitor.eventosRecentes(1000)) {
            if (evento.tipo == TipoEvento::TRABALHO_REJEITADO &&
                evento.mensagem.find("o sistema está sendo encerrado") != std::string::npos) {
                total++;
            }
        }
        return total;
    }

    Configuracao config;
    Portao antesDeReservar, vagaReservada, registrado, esperaTerminou, permissaoObtida, filaCheia;
    Relogio relogio;
    Monitoramento monitor;
    Spooler spooler;
    std::atomic<int> aceitos{0}, recusados{0}, reenviados{0}, reenviosRecusados{0};
};
using BancadaPtr = std::shared_ptr<BancadaDoSpooler>;

// Abre todos os portões no fim do bloco. Declare DEPOIS das tarefas: assim elas
// são liberadas antes de o destrutor delas esperar.
struct AbreNoFim {
    BancadaPtr bancada;
    ~AbreNoFim() { bancada->abrirTodos(); }
};

Tarefa enviarEmOutraThread(const BancadaPtr& b, const std::string& nome) {
    return Tarefa([b, nome] {
        if (b->spooler.enviarTrabalho(1, nome, nome + ".pdf", 1).has_value()) b->aceitos++;
        else b->recusados++;
    });
}

Tarefa reenviarEmOutraThread(const BancadaPtr& b, int idTrabalho) {
    return Tarefa([b, idTrabalho] {
        std::string erro;
        if (b->spooler.reenviarDaDLQ(idTrabalho, erro)) b->reenviados++;
        else b->reenviosRecusados++;
    });
}

struct EstadoDoSpooler {
    int vagas = 0;  // valor real do semáforo
    int registrados = 0;
    int emitidos = 0;
    int baixas = 0;
    int ocupacao = 0;
};

// Compara o estado medido com o esperado. Só use com as outras threads paradas.
void conferirEstado(Verificacao& v, BancadaDoSpooler& b, const std::string& momento, const EstadoDoSpooler& esperado) {
    const Acesso::Contagem c = Acesso::contar(b.spooler);
    const EstadoDoSpooler medido{Acesso::medirVagas(b.spooler), c.registrados, c.emitidos, c.baixas,
                                 b.spooler.foto().ocupacao};
    auto texto = [](const EstadoDoSpooler& e) {
        return "vagas=" + std::to_string(e.vagas) + " registrados=" + std::to_string(e.registrados) +
               " sinais=" + std::to_string(e.emitidos) + " baixas=" + std::to_string(e.baixas) +
               " ocupação=" + std::to_string(e.ocupacao);
    };
    const bool igual = medido.vagas == esperado.vagas && medido.registrados == esperado.registrados &&
                       medido.emitidos == esperado.emitidos && medido.baixas == esperado.baixas &&
                       medido.ocupacao == esperado.ocupacao;
    v.verificar(igual, momento + ": " + texto(medido) + (igual ? "" : "  (ESPERADO: " + texto(esperado) + ")"));
}

// Tudo o que precisa ser verdade depois que um sistema foi encerrado. Devolve ""
// ou a descrição do primeiro problema.
std::string problemaDepoisDeEncerrar(PrintFlow& sistema) {
    const FotoSistema foto = sistema.foto(0);
    const FotoSpooler& s = foto.spooler;
    const Acesso::Contagem c = Acesso::contar(sistema.spooler());
    const int vagas = Acesso::medirVagas(sistema.spooler());

    std::set<int> ids;
    long long paginas = 0;
    for (const auto* lista : {&s.fila, &s.concluidos, &s.dlq}) {
        for (const TrabalhoImpressao& t : *lista) {
            ids.insert(t.id);
            paginas += t.paginasImpressas();
        }
    }
    const size_t guardados = s.fila.size() + s.concluidos.size() + s.dlq.size();
    auto diferente = [](const std::string& nome, long long medido, long long esperado) {
        return nome + ": " + std::to_string(medido) + ", esperado " + std::to_string(esperado);
    };
    const long long recebidos = contagem(foto, TipoEvento::TRABALHO_RECEBIDO);
    if (recebidos != static_cast<long long>(guardados)) return diferente("trabalhos guardados", static_cast<long long>(guardados), recebidos);
    if (ids.size() != guardados) return diferente("ids únicos", static_cast<long long>(ids.size()), static_cast<long long>(guardados));
    if (paginas != foto.paginasImpressas) return diferente("páginas dos trabalhos", paginas, foto.paginasImpressas);
    if (s.ocupacao != static_cast<int>(s.fila.size())) return diferente("ocupação", s.ocupacao, static_cast<long long>(s.fila.size()));
    if (vagas != s.capacidade - s.ocupacao) return diferente("vagas livres", vagas, s.capacidade - s.ocupacao);
    if (s.picoDeOcupacao > s.capacidade) return diferente("pico de ocupação", s.picoDeOcupacao, s.capacidade);
    if (c.registrados != 0) return diferente("produtores registrados", c.registrados, 0);
    if (c.baixas != c.emitidos) return diferente("baixas", c.baixas, c.emitidos);
    for (const FotoProcesso& processo : foto.processos) {
        if (processo.estado != EstadoProcesso::ENCERRADO) return "o processo " + processo.nome + " não terminou";
    }
    return "";
}

void verificarEncerrado(Verificacao& v, PrintFlow& sistema) {
    const std::string problema = problemaDepoisDeEncerrar(sistema);
    v.verificar(problema.empty(), problema.empty()
                                      ? "estado final consistente: trabalhos, páginas, vagas e threads"
                                      : "estado final inconsistente -> " + problema);
}

// Número de sequência do ÚLTIMO evento desse tipo cuja mensagem contém 'trecho' (0 = nenhum).
long long sequenciaDe(const std::vector<Evento>& eventos, TipoEvento tipo, const std::string& trecho = "") {
    long long sequencia = 0;
    for (const Evento& evento : eventos) {
        if (evento.tipo == tipo && evento.mensagem.find(trecho) != std::string::npos) sequencia = evento.sequencia;
    }
    return sequencia;
}

int quantosEventos(const std::vector<Evento>& eventos, const std::string& trecho) {
    return static_cast<int>(std::count_if(eventos.begin(), eventos.end(), [&](const Evento& evento) {
        return evento.mensagem.find(trecho) != std::string::npos;
    }));
}

// =============================================================================
// 17 — Encerramento com o spool cheio e vários produtores bloqueados
// =============================================================================
void cenario17(Verificacao& v) {
    const int PRODUTORES = 8;
    {
        v.passo("Parte A (passo a passo): capacidade 2, spool cheio e 8 produtores parados ANTES de esperar");
        auto b = std::make_shared<BancadaDoSpooler>(2, 100000.0);  // esperariam ~33 min reais
        b->ocuparVagas(2);
        b->registrado.fechar();
        b->permissaoObtida.fechar();
        std::vector<Tarefa> produtores;
        AbreNoFim abre{b};
        for (int i = 1; i <= PRODUTORES; i++) produtores.push_back(enviarEmOutraThread(b, "P" + std::to_string(i)));
        v.verificar(b->registrado.esperarParadas(PRODUTORES), "os 8 produtores se registraram para esperar vaga");
        conferirEstado(v, *b, "antes do corte", {0, 8, 0, 0, 2});
        b->spooler.encerrar();
        conferirEstado(v, *b, "logo depois do corte (1 sinal por produtor)", {8, 8, 8, 0, 2});

        bool umaPorProdutor = true;  // os laços param no primeiro erro, para não somar vários prazos
        for (int i = 1; i <= PRODUTORES && umaPorProdutor; i++) {
            b->registrado.liberarUma();
            umaPorProdutor = b->permissaoObtida.esperarParadas(i) && umaPorProdutor;
            umaPorProdutor = Acesso::medirVagas(b->spooler) == PRODUTORES - i && umaPorProdutor;
            umaPorProdutor = Acesso::contar(b->spooler).baixas == 0 && umaPorProdutor;
        }
        v.verificar(umaPorProdutor, "cada produtor pegou exatamente 1 permissão (vagas: 8, 7, 6 ... 0), ainda sem dar baixa");
        conferirEstado(v, *b, "os 8 com permissão", {0, 8, 8, 0, 2});

        bool umaBaixaPorVez = umaPorProdutor;
        for (int i = 1; i <= PRODUTORES && umaBaixaPorVez; i++) {
            b->permissaoObtida.liberarUma();
            umaBaixaPorVez = esperarAte([&] { return Acesso::contar(b->spooler).baixas == i; }) && umaBaixaPorVez;
            umaBaixaPorVez = Acesso::contar(b->spooler).registrados == PRODUTORES - i && umaBaixaPorVez;
            umaBaixaPorVez = Acesso::medirVagas(b->spooler) == 0 && umaBaixaPorVez;
        }
        v.verificar(umaBaixaPorVez, "cada baixa tira 1 produtor do registro e NÃO devolve nada ao semáforo");
        b->abrirTodos();  // se algo falhou acima, solta quem ainda estiver parado
        v.verificar(concluirTodas(produtores), "as 8 threads terminaram");
        conferirEstado(v, *b, "no fim (vagas = capacidade - ocupação)", {0, 0, 8, 8, 2});

        const FotoSpooler foto = b->spooler.foto();
        v.verificar(b->aceitos == 0 && b->recusados == PRODUTORES && b->rejeicoesPorEncerramento() == PRODUTORES,
                    "8 rejeições, todas com o motivo certo: \"o sistema está sendo encerrado\"");
        v.verificar(foto.fila.size() == 2 && foto.fila[0].id == 1 && foto.fila[1].id == 2,
                    "a fila tem só os 2 trabalhos de antes do corte");
    }
    {
        v.passo("Parte B (espera de verdade): os produtores esperam no semáforo e o encerramento os acorda");
        auto b = std::make_shared<BancadaDoSpooler>(2, 100000.0);
        b->ocuparVagas(2);
        b->esperaTerminou.fechar();
        std::vector<Tarefa> produtores;
        AbreNoFim abre{b};
        for (int i = 1; i <= PRODUTORES; i++) produtores.push_back(enviarEmOutraThread(b, "P" + std::to_string(i)));
        v.verificar(esperarAte([&] { return Acesso::contar(b->spooler).registrados == PRODUTORES; }),
                    "8 produtores registrados, sem pausa antes da espera");
        conferirEstado(v, *b, "antes do corte", {0, 8, 0, 0, 2});
        b->spooler.encerrar();
        v.verificar(b->esperaTerminou.esperarParadas(PRODUTORES), "o encerramento acordou os 8");
        conferirEstado(v, *b, "todos acordaram com permissão", {0, 8, 8, 0, 2});
        b->esperaTerminou.abrir();
        v.verificar(concluirTodas(produtores), "as 8 threads terminaram");
        conferirEstado(v, *b, "no fim", {0, 0, 8, 8, 2});
    }
    {
        v.passo("Parte C (sistema completo): o mesmo com PrintFlow::encerrar()");
        Configuracao config = configuracaoDeTeste(20.0);
        config.capacidadeDoSpool = 2;
        config.esperaMaximaPorVaga = 100000.0;
        auto sistema = std::make_shared<PrintFlow>(config);
        v.verificar(!Acesso::temGancho(sistema->spooler()), "um PrintFlow comum não tem gancho de teste ligado");
        sistema->iniciar();
        sistema->adicionarWorker("worker-1");
        sistema->criarProcesso("P0", {{"a.pdf", 1}, {"b.pdf", 1}});
        esperarAte([&] { return sistema->foto(0).spooler.ocupacao == 2; });
        for (int i = 1; i <= PRODUTORES; i++) sistema->criarProcesso("P" + std::to_string(i), {{"extra.pdf", 1}});
        v.verificar(esperarAte([&] { return Acesso::contar(sistema->spooler()).registrados == PRODUTORES; }),
                    "8 processos bloqueados esperando vaga");
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        const bool terminou = encerramento.concluir();
        v.verificar(terminou, "encerrar() terminou sem esperar o tempo máximo das vagas");
        if (terminou) {
            v.verificar(contagem(sistema->foto(0), TipoEvento::TRABALHO_REJEITADO) == PRODUTORES,
                        "os 8 pedidos bloqueados foram rejeitados");
            verificarEncerrado(v, *sistema);
        }
    }
}

// =============================================================================
// 18 — As janelas críticas do corte (cada uma forçada com portões)
// =============================================================================
// Uma chamada que já estava em andamento pega o sinal de um produtor.
// devolveAntes = true: ela o devolve antes de o produtor tentar de novo.
void testarSinalEmprestado(Verificacao& v, bool comReenvio, bool devolveAntes) {
    v.passo(std::string("Parte D: ") + (comReenvio ? "reenvio da DLQ" : "envio") +
            " em andamento pega o sinal do produtor P e " +
            (devolveAntes ? "devolve ANTES de P tentar de novo" : "só devolve DEPOIS que P já está tentando"));
    auto b = std::make_shared<BancadaDoSpooler>(1, 1.0);  // a espera de P dura só 20 ms reais
    const int idNaDLQ = comReenvio ? b->criarNaDLQ() : 0;
    b->ocuparVagas(1);
    b->registrado.fechar();
    std::vector<Tarefa> tarefas;
    AbreNoFim abre{b};
    tarefas.push_back(enviarEmOutraThread(b, "P"));
    bool ok = b->registrado.esperarParadas(1);
    b->antesDeReservar.fechar();
    b->vagaReservada.fechar();
    b->esperaTerminou.fechar();
    b->permissaoObtida.fechar();
    tarefas.push_back(comReenvio ? reenviarEmOutraThread(b, idNaDLQ) : enviarEmOutraThread(b, "Q"));
    ok = b->antesDeReservar.esperarParadas(1) && ok;
    v.verificar(ok, "P está registrado; a outra chamada passou da entrada, mas ainda não tem vaga");

    b->spooler.encerrar();
    conferirEstado(v, *b, "depois do corte", {1, 1, 1, 0, 1});
    b->antesDeReservar.liberarUma();
    v.verificar(b->vagaReservada.esperarParadas(1), "a outra chamada pegou o sinal");
    conferirEstado(v, *b, "sinal emprestado", {0, 1, 1, 0, 1});
    b->registrado.liberarUma();
    v.verificar(b->esperaTerminou.esperarParadas(1), "a espera de P acabou sem permissão");
    conferirEstado(v, *b, "P sem permissão", {0, 1, 1, 0, 1});

    if (devolveAntes) {
        b->vagaReservada.liberarUma();
        v.verificar(tarefas[1].concluir(), "a outra chamada não inseriu, devolveu o sinal e terminou");
        conferirEstado(v, *b, "sinal devolvido", {1, 1, 1, 0, 1});
        b->esperaTerminou.liberarUma();
    } else {
        b->esperaTerminou.liberarUma();
        v.verificar(!b->permissaoObtida.esperarParadas(1, std::chrono::milliseconds(200)) &&
                        Acesso::contar(b->spooler).baixas == 0,
                    "P tenta de novo, mas não obtém nada enquanto o sinal está emprestado");
        b->vagaReservada.liberarUma();
        v.verificar(tarefas[1].concluir(), "a outra chamada não inseriu, devolveu o sinal e terminou");
    }
    v.verificar(b->permissaoObtida.esperarParadas(1), "P obteve o seu sinal");
    conferirEstado(v, *b, "P com permissão, antes da baixa", {0, 1, 1, 0, 1});
    b->permissaoObtida.abrir();
    v.verificar(concluirTodas(tarefas), "as duas threads terminaram");
    conferirEstado(v, *b, "no fim", {0, 0, 1, 1, 1});

    const FotoSpooler foto = b->spooler.foto();
    v.verificar(b->aceitos == 0 && b->reenviados == 0 && foto.fila.size() == 1 && foto.picoDeOcupacao == 1,
                "nada entrou depois do corte e a ocupação nunca passou da capacidade");
    v.verificar(b->rejeicoesPorEncerramento() == (comReenvio ? 1 : 2), "todas as rejeições têm o motivo certo");
    if (comReenvio) {
        v.verificar(b->reenviosRecusados == 1 && foto.dlq.size() == 1 && foto.dlq[0].id == idNaDLQ &&
                        foto.dlq[0].falhas == 1 && foto.dlq[0].estado == EstadoTrabalho::FALHOU,
                    "o trabalho continua na DLQ, sem nenhuma alteração");
    }
}

void cenario18(Verificacao& v) {
    {
        v.passo("Parte A: o corte acontece depois de FILA_CHEIA e antes de o produtor se registrar");
        auto b = std::make_shared<BancadaDoSpooler>(1, 100000.0);
        b->ocuparVagas(1);
        b->filaCheia.fechar();
        b->monitor.definirOuvinte([portao = &b->filaCheia](const Evento& evento) {
            if (evento.tipo == TipoEvento::FILA_CHEIA) portao->passar();
        });
        std::vector<Tarefa> tarefas;
        AbreNoFim abre{b};
        tarefas.push_back(enviarEmOutraThread(b, "Q"));
        v.verificar(b->filaCheia.esperarParadas(1), "Q encontrou o spool cheio e ainda não se registrou");
        conferirEstado(v, *b, "antes do corte", {0, 0, 0, 0, 1});
        b->spooler.encerrar();
        conferirEstado(v, *b, "depois do corte (ninguém registrado = nenhum sinal)", {0, 0, 0, 0, 1});
        b->filaCheia.abrir();
        v.verificar(concluirTodas(tarefas), "Q desistiu na hora, sem esperar vaga");
        conferirEstado(v, *b, "no fim", {0, 0, 0, 0, 1});
        v.verificar(b->recusados == 1 && b->rejeicoesPorEncerramento() == 1,
                    "o motivo informado é o encerramento (e não \"nenhuma vaga abriu\")");
    }
    for (bool comReenvio : {false, true}) {
        v.passo(std::string("Parte B: o corte acontece entre reservar a vaga e inserir (") +
                (comReenvio ? "reenvio da DLQ)" : "envio)"));
        auto b = std::make_shared<BancadaDoSpooler>(2, 100000.0);
        const int idNaDLQ = comReenvio ? b->criarNaDLQ() : 0;
        b->ocuparVagas(1);
        b->vagaReservada.fechar();
        std::vector<Tarefa> tarefas;
        AbreNoFim abre{b};
        tarefas.push_back(comReenvio ? reenviarEmOutraThread(b, idNaDLQ) : enviarEmOutraThread(b, "Q"));
        v.verificar(b->vagaReservada.esperarParadas(1), "a chamada reservou a última vaga e ainda não inseriu");
        conferirEstado(v, *b, "antes do corte", {0, 0, 0, 0, 1});
        b->spooler.encerrar();
        conferirEstado(v, *b, "depois do corte", {0, 0, 0, 0, 1});
        b->vagaReservada.abrir();
        v.verificar(concluirTodas(tarefas), "a chamada terminou");
        conferirEstado(v, *b, "no fim (a vaga foi devolvida)", {1, 0, 0, 0, 1});
        const FotoSpooler foto = b->spooler.foto();
        v.verificar(b->aceitos == 0 && b->reenviados == 0 && foto.fila.size() == 1, "nada foi inserido depois do corte");
        if (comReenvio) {
            v.verificar(b->reenviosRecusados == 1 && foto.dlq.size() == 1 && foto.dlq[0].id == idNaDLQ &&
                            foto.dlq[0].falhas == 1,
                        "o trabalho continua na DLQ, sem nenhuma alteração");
        } else {
            v.verificar(b->recusados == 1 && b->rejeicoesPorEncerramento() == 1, "o motivo informado é o encerramento");
        }
    }
    {
        v.passo("Parte C: a espera do produtor acaba ao mesmo tempo que o corte");
        auto b = std::make_shared<BancadaDoSpooler>(1, 1.0);  // a espera dura só 20 ms reais
        b->ocuparVagas(1);
        b->esperaTerminou.fechar();
        b->permissaoObtida.fechar();
        std::vector<Tarefa> tarefas;
        AbreNoFim abre{b};
        tarefas.push_back(enviarEmOutraThread(b, "P"));
        v.verificar(b->esperaTerminou.esperarParadas(1), "a espera de P acabou, mas ele ainda está registrado");
        conferirEstado(v, *b, "antes do corte", {0, 1, 0, 0, 1});
        b->spooler.encerrar();
        conferirEstado(v, *b, "depois do corte (P foi contado)", {1, 1, 1, 0, 1});
        b->esperaTerminou.abrir();
        v.verificar(b->permissaoObtida.esperarParadas(1), "P voltou e pegou o sinal dele");
        conferirEstado(v, *b, "P com permissão, antes da baixa", {0, 1, 1, 0, 1});
        b->permissaoObtida.abrir();
        v.verificar(concluirTodas(tarefas), "P terminou");
        conferirEstado(v, *b, "no fim", {0, 0, 1, 1, 1});
        v.verificar(b->recusados == 1 && b->rejeicoesPorEncerramento() == 1, "o motivo informado é o encerramento");
    }
    for (bool comReenvio : {false, true}) {
        for (bool devolveAntes : {true, false}) testarSinalEmprestado(v, comReenvio, devolveAntes);
    }
}

// =============================================================================
// 19 — Encerramento com tudo acontecendo ao mesmo tempo (carga)
// =============================================================================
void cenario19(Verificacao& v) {
    const int RODADAS = 20;
    v.passo("20 rodadas: envios, conclusões, falhas, reparos e reenvios da DLQ durante DOIS encerrar() simultâneos");
    v.info("Este teste repete a disputa, mas não controla a ordem das threads (quem faz isso é o cenário 18).");
    int consistentes = 0;
    int sinais = 0;
    std::string primeiroProblema;
    for (int rodada = 0; rodada < RODADAS; rodada++) {
        Configuracao config = configuracaoDeTeste(2.0);
        config.capacidadeDoSpool = 4;
        config.esperaMaximaPorVaga = 100000.0;
        config.limiteDeFalhas = 1;
        auto sistema = std::make_shared<PrintFlow>(config);
        auto parar = std::make_shared<std::atomic<bool>>(false);
        sistema->iniciar();
        const int idA = sistema->adicionarImpressora("A", 20.0);
        sistema->adicionarImpressora("B", 30.0);
        for (int p = 1; p <= 6; p++) {
            std::vector<PedidoDeImpressao> pedidos;
            for (int k = 1; k <= 10; k++) pedidos.push_back({"doc_" + std::to_string(k) + ".pdf", 1 + (p + k) % 3});
            sistema->criarProcesso("P" + std::to_string(p), pedidos);
        }
        Tarefa caos([sistema, parar, idA] {
            while (!parar->load()) {
                sistema->falharImpressora(idA);
                sistema->repararImpressora(idA);
                std::string erro;
                for (const TrabalhoImpressao& t : sistema->foto(0).spooler.dlq) sistema->reenviarDaDLQ(t.id, erro);
                std::this_thread::yield();
            }
        });
        // Cada rodada encerra num momento diferente do trabalho.
        esperarAte([&] { return sistema->foto(0).spooler.concluidos.size() >= static_cast<size_t>(rodada); }, 5.0);

        Tarefa primeira([sistema] { sistema->encerrar(); });
        Tarefa segunda([sistema] { sistema->encerrar(); });
        const bool terminou1 = primeira.concluir();
        const bool terminou2 = segunda.concluir();
        *parar = true;
        const bool terminou3 = caos.concluir();
        std::string problema;
        if (!terminou1 || !terminou2 || !terminou3) problema = "alguma thread não terminou no prazo";
        else problema = problemaDepoisDeEncerrar(*sistema);
        if (problema.empty()) consistentes++;
        else if (primeiroProblema.empty()) primeiroProblema = "rodada " + std::to_string(rodada + 1) + ": " + problema;
        sinais += Acesso::contar(sistema->spooler()).emitidos;
    }
    v.verificar(consistentes == RODADAS,
                std::to_string(consistentes) + "/" + std::to_string(RODADAS) +
                    " rodadas sem trabalho perdido ou repetido, com páginas e vagas certas" +
                    (primeiroProblema.empty() ? "" : " -> " + primeiroProblema));
    v.info("produtores que estavam esperando vaga no momento do corte (soma): " + std::to_string(sinais));
}

// =============================================================================
// 20 — Ciclo de vida das threads: remoções x encerramento
// =============================================================================
// Escalonador, gerenciador e spooler montados à mão, para parar a thread da
// impressora no meio da remoção.
struct BancadaDoGerenciador {
    BancadaDoGerenciador()
        : config(configuracaoDeTeste(20.0)),
          relogio(config.msReaisPorSegundoSimulado),
          monitor(relogio, 1000, true),
          spooler(config, relogio, monitor),
          gerenciador(relogio, spooler, monitor),
          escalonador(spooler, gerenciador, monitor, PoliticaEscalonamento::FIFO) {}
    ~BancadaDoGerenciador() {
        interrupcao.abrir();
        spooler.encerrar();
        gerenciador.pararDespacho();
    }
    Portao interrupcao;  // primeiro: é destruído por último, depois das threads
    Configuracao config;
    Relogio relogio;
    Monitoramento monitor;
    Spooler spooler;
    GerenciadorImpressoras gerenciador;
    Escalonador escalonador;
};

void testarRemocaoDuranteEncerramento(Verificacao& v, bool removerWorker) {
    v.passo(std::string("Parte B: ") + (removerWorker ? "removerWorker()" : "removerImpressora() imediata") +
            " em andamento quando o encerramento chega");
    auto b = std::make_shared<BancadaDoGerenciador>();
    b->interrupcao.fechar();
    b->monitor.definirOuvinte([portao = &b->interrupcao](const Evento& evento) {
        if (evento.tipo == TipoEvento::TRABALHO_INTERROMPIDO) portao->passar();
    });
    const int idWorker = b->gerenciador.adicionarWorker("worker-1");
    const int idImpressora = b->gerenciador.adicionarImpressora("A", 1.0, idWorker);
    b->escalonador.iniciar();
    b->spooler.enviarTrabalho(1, "P1", "longo.pdf", 100);
    const bool imprimindo = esperarAte([&] {
        const std::vector<FotoWorker> workers = b->gerenciador.foto();
        return !workers.empty() && workers[0].trabalhosAtivos == 1;
    });
    Tarefa remocao([b, removerWorker, idWorker, idImpressora] {
        if (removerWorker) b->gerenciador.removerWorker(idWorker);
        else b->gerenciador.removerImpressora(idImpressora, false);
    });
    v.verificar(imprimindo && b->interrupcao.esperarParadas(1),
                "a impressora saiu do registro, mas a thread dela ainda está viva (parada pelo teste)");
    b->spooler.encerrar();
    b->gerenciador.pararDespacho();
    Tarefa encerramento([b] { b->gerenciador.encerrarImpressoras(); });
    v.verificar(!encerramento.terminou(std::chrono::milliseconds(300)),
                "encerrarImpressoras() não retorna enquanto essa thread estiver viva");
    b->interrupcao.abrir();
    const bool terminaram = encerramento.concluir() && remocao.concluir();
    v.verificar(terminaram, "liberada a thread, a remoção e o encerramento terminaram");
    const FotoSpooler foto = b->spooler.foto();
    v.verificar(foto.fila.size() == 1 && foto.ocupacao == 1 && foto.fila[0].falhas == 0 &&
                    foto.fila[0].interrupcoes == 1,
                "o trabalho voltou para a fila, sem contar como falha");
}

void cenario20(Verificacao& v) {
    {
        v.passo("Parte A: encerrar() durante uma remoção GRACIOSA (trabalho de 3000 páginas, ~30 s reais)");
        auto sistema = std::make_shared<PrintFlow>(configuracaoDeTeste(20.0));
        sistema->iniciar();
        const int idA = sistema->adicionarImpressora("A", 2.0);  // 10 ms reais por página
        sistema->criarProcesso("P1", {{"longo.pdf", 3000}});
        esperarAte([&] { return sistema->foto(0).paginasImpressas >= 1; });
        Tarefa remocao([sistema, idA] { sistema->removerImpressora(idA, true); });
        const bool saiuDoRegistro = esperarAte([&] {
            const FotoSistema f = sistema->foto(0);
            return acharImpressora(f, idA) == nullptr;
        });
        const long long paginasAntes = sistema->foto(0).paginasImpressas;
        const bool continuou = esperarAte([&] { return sistema->foto(0).paginasImpressas > paginasAntes; });
        v.verificar(saiuDoRegistro && continuou, "a impressora já saiu do registro e continua confirmando páginas");

        Tarefa encerramento([sistema] { sistema->encerrar(); });
        const bool terminou = encerramento.concluir();
        v.verificar(terminou, "encerrar() interrompeu a remoção graciosa em vez de esperar o trabalho terminar");
        v.verificar(terminou && remocao.concluir(), "quem pediu a remoção também terminou");
        if (terminou) {
            const FotoSistema foto = sistema->foto(1000);
            const long long interrompido = sequenciaDe(foto.eventos, TipoEvento::TRABALHO_INTERROMPIDO, "encerramento do sistema");
            const long long devolvido = sequenciaDe(foto.eventos, TipoEvento::TRABALHO_DEVOLVIDO);
            const long long removida = sequenciaDe(foto.eventos, TipoEvento::IMPRESSORA_REMOVIDA,
                                                   "graciosa, mas o trabalho atual foi interrompido: encerramento do sistema");
            const long long encerrado = sequenciaDe(foto.eventos, TipoEvento::SISTEMA, "encerrado: todas as threads terminaram");
            v.verificar(0 < interrompido && interrompido < devolvido && devolvido < removida && removida < encerrado,
                        "ordem dos eventos: INTERROMPIDO, DEVOLVIDO, REMOVIDA (com o motivo real) e só então \"encerrado\"");
            const FotoSpooler& s = foto.spooler;
            v.verificar(s.fila.size() == 1 && s.fila[0].falhas == 0 && s.fila[0].interrupcoes == 1 &&
                            s.fila[0].paginasImpressas() > paginasAntes &&
                            s.fila[0].paginasImpressas() == foto.paginasImpressas,
                        "progresso preservado sem contar falha: " + std::to_string(foto.paginasImpressas) +
                            " páginas confirmadas, e nenhuma delas voltou para a fila");
            verificarEncerrado(v, *sistema);
        }
    }
    for (bool removerWorker : {false, true}) testarRemocaoDuranteEncerramento(v, removerWorker);
    {
        v.passo("Parte C: duas chamadas a encerrar() ao mesmo tempo e depois mais uma");
        auto sistema = std::make_shared<PrintFlow>(configuracaoDeTeste(20.0));
        auto portao = std::make_shared<Portao>();
        auto segundaRetornou = std::make_shared<std::atomic<bool>>(false);
        auto segundaViuOFim = std::make_shared<std::atomic<bool>>(false);
        sistema->iniciar();
        portao->fechar();
        sistema->monitoramento().definirOuvinte([portao](const Evento& evento) {
            if (evento.tipo == TipoEvento::SISTEMA && evento.mensagem.rfind("encerrando", 0) == 0) portao->passar();
        });
        Tarefa primeira([sistema] { sistema->encerrar(); });
        v.verificar(portao->esperarParadas(1), "a 1ª chamada está no meio do encerramento (parada pelo teste)");
        Tarefa segunda([sistema, segundaRetornou, segundaViuOFim] {
            sistema->encerrar();
            // Marca ANTES de ler os eventos: a 1ª chamada está parada segurando a
            // trava do Monitoramento, e esperar por essa trava pareceria (sem ser)
            // esperar o encerramento.
            *segundaRetornou = true;
            *segundaViuOFim = sequenciaDe(sistema->monitoramento().eventosRecentes(10), TipoEvento::SISTEMA,
                                          "encerrado: todas as threads terminaram") > 0;
        });
        v.verificar(!segunda.terminou(std::chrono::milliseconds(300)) && !*segundaRetornou,
                    "a 2ª chamada espera a 1ª terminar");
        portao->abrir();
        const bool terminaram = primeira.concluir() && segunda.concluir();
        v.verificar(terminaram && *segundaViuOFim, "quando a 2ª retornou, o encerramento já tinha terminado");
        if (terminaram) {
            const long long antes = contagem(sistema->foto(0), TipoEvento::SISTEMA);
            sistema->encerrar();
            std::string erro;
            v.verificar(contagem(sistema->foto(0), TipoEvento::SISTEMA) == antes && !sistema->iniciar(&erro) && !erro.empty(),
                        "uma 3ª chamada não faz nada, e o sistema não pode ser iniciado de novo");
        }
    }
    {
        v.passo("Parte D: o worker para de responder durante uma remoção graciosa");
        auto sistema = std::make_shared<PrintFlow>(configuracaoDeTeste(20.0));
        sistema->iniciar();
        const int idWorker = sistema->adicionarWorker("worker-1");
        const int idA = sistema->adicionarImpressora("A", 2.0, idWorker);
        sistema->criarProcesso("P1", {{"longo.pdf", 3000}});
        esperarAte([&] { return sistema->foto(0).paginasImpressas >= 1; });
        Tarefa remocao([sistema, idA] { sistema->removerImpressora(idA, true); });
        const bool saiuDoRegistro = esperarAte([&] {
            const FotoSistema f = sistema->foto(0);
            return acharImpressora(f, idA) == nullptr;
        });
        sistema->simularFalhaDoWorker(idWorker);
        const bool terminou = remocao.concluir();
        v.verificar(saiuDoRegistro && terminou, "sem comunicação, a remoção virou imediata e terminou");
        if (terminou) {
            const FotoSistema foto = sistema->foto(1000);
            v.verificar(foto.spooler.fila.size() == 1 && foto.spooler.fila[0].falhas == 0 &&
                            foto.spooler.fila[0].paginasImpressas() == foto.paginasImpressas &&
                            sequenciaDe(foto.eventos, TipoEvento::IMPRESSORA_REMOVIDA, "interrompido: impressora removida") > 0,
                        "o trabalho voltou com o progresso e o evento conta o que aconteceu");
        }
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        v.verificar(encerramento.concluir(), "o sistema encerrou normalmente");
    }
}

// =============================================================================
// 21 — Falhas, reparos e remoções disputando a mesma impressora
// =============================================================================
void cenario21(Verificacao& v) {
    {
        const int RODADAS = 30;
        v.passo("Parte A: 30 vezes, a impressora falha e é removida logo em seguida");
        Configuracao config = configuracaoDeTeste(5.0);
        config.limiteDeFalhas = 0;  // sem limite: o trabalho acumula as falhas
        auto sistema = std::make_shared<PrintFlow>(config);
        sistema->iniciar();
        sistema->adicionarWorker("worker-1");
        sistema->criarProcesso("P1", {{"azarado.pdf", 50000}});
        int ocupadas = 0;
        for (int i = 1; i <= RODADAS; i++) {
            const int id = sistema->adicionarImpressora("R" + std::to_string(i), 1.0);
            if (esperarAte([&] {
                    const FotoSistema f = sistema->foto(0);
                    const FotoImpressora* impressora = acharImpressora(f, id);
                    return impressora != nullptr && impressora->trabalho.has_value();
                })) {
                ocupadas++;
            }
            sistema->falharImpressora(id);
            sistema->removerImpressora(id, false);
        }
        const FotoSistema foto = sistema->foto(0);
        const int falhas = foto.spooler.fila.empty() ? -1 : foto.spooler.fila.front().falhas;
        v.verificar(ocupadas == RODADAS && falhas == RODADAS,
                    "a remoção nunca apagou uma falha: " + std::to_string(falhas) + "/" + std::to_string(RODADAS) + " contadas");
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        if (encerramento.concluir()) verificarEncerrado(v, *sistema);
        else v.verificar(false, "encerrar() não terminou no prazo");
    }
    {
        const int RODADAS = 40;
        v.passo("Parte B: 40 remoções disputando com a conclusão de um trabalho de 1 página");
        auto sistema = std::make_shared<PrintFlow>(configuracaoDeTeste(5.0));
        sistema->iniciar();
        sistema->adicionarWorker("worker-1");
        for (int i = 1; i <= RODADAS; i++) {
            const int id = sistema->adicionarImpressora("X" + std::to_string(i), 2.5);  // 2 ms reais por página
            sistema->criarProcesso("", {{"pagina_" + std::to_string(i) + ".pdf", 1}});
            esperarAte([&] {
                const FotoSistema f = sistema->foto(0);
                const FotoImpressora* impressora = acharImpressora(f, id);
                return impressora != nullptr && (impressora->trabalho.has_value() || impressora->trabalhosConcluidos > 0);
            });
            std::this_thread::sleep_for(std::chrono::microseconds(300 * (i % 8)));  // muda o ponto da disputa
            sistema->removerImpressora(id, false);
        }
        sistema->adicionarImpressora("Final", 1000.0);
        const bool terminou = sistema->spooler().aguardarConcluidos(RODADAS, 2000.0);
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        const bool encerrou = encerramento.concluir();
        const FotoSistema foto = sistema->foto(0);
        v.verificar(terminou && foto.spooler.concluidos.size() == static_cast<size_t>(RODADAS) &&
                        foto.paginasImpressas == RODADAS,
                    "os 40 foram concluídos uma única vez: " + std::to_string(foto.spooler.concluidos.size()) +
                        " trabalhos e " + std::to_string(foto.paginasImpressas) + " páginas");
        if (encerrou) verificarEncerrado(v, *sistema);
        else v.verificar(false, "encerrar() não terminou no prazo");
    }
    {
        const int RODADAS = 20;
        v.passo("Parte C: três threads removem, falham e reparam a MESMA impressora (20 vezes)");
        Configuracao config = configuracaoDeTeste(5.0);
        config.limiteDeFalhas = 0;
        auto sistema = std::make_shared<PrintFlow>(config);
        sistema->iniciar();
        sistema->adicionarWorker("worker-1");
        sistema->criarProcesso("P1", {{"disputado.pdf", 50000}});
        int removidas = 0;
        bool todasTerminaram = true;
        for (int i = 1; i <= RODADAS; i++) {
            const int id = sistema->adicionarImpressora("Y" + std::to_string(i), 50.0);
            auto sucessos = std::make_shared<std::atomic<int>>(0);
            std::vector<Tarefa> tarefas;
            tarefas.emplace_back([sistema, id] { for (int k = 0; k < 50; k++) sistema->falharImpressora(id); });
            tarefas.emplace_back([sistema, id] { for (int k = 0; k < 50; k++) sistema->repararImpressora(id); });
            for (int k = 0; k < 2; k++) {  // duas remoções ao mesmo tempo: só uma pode dar certo
                tarefas.emplace_back([sistema, id, sucessos, i] {
                    if (sistema->removerImpressora(id, i % 2 == 0)) (*sucessos)++;
                });
            }
            // A graciosa pode estar imprimindo 50000 páginas: simula a queda do
            // worker para ela terminar e depois o recupera.
            if (i % 2 == 0) {
                const int idWorker = sistema->foto(0).workers.front().id;
                esperarAte([&] {
                    const FotoSistema f = sistema->foto(0);
                    return acharImpressora(f, id) == nullptr;
                });
                sistema->simularFalhaDoWorker(idWorker);
                todasTerminaram = concluirTodas(tarefas) && todasTerminaram;
                sistema->recuperarWorker(idWorker);
            } else {
                todasTerminaram = concluirTodas(tarefas) && todasTerminaram;
            }
            removidas += sucessos->load();
        }
        v.verificar(todasTerminaram && removidas == RODADAS,
                    "nenhuma thread travou, e cada impressora foi removida exatamente uma vez (" +
                        std::to_string(removidas) + "/" + std::to_string(RODADAS) + ")");
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        if (encerramento.concluir()) verificarEncerrado(v, *sistema);
        else v.verificar(false, "encerrar() não terminou no prazo");
    }
    {
        v.passo("Parte D: com timeoutOffline < limiteDegradado, um worker mudo não pode \"se recuperar\" sozinho");
        Configuracao config = configuracaoDeTeste(20.0);
        config.intervaloHeartbeat = 0.2;
        config.limiteDegradado = 1000.0;
        config.timeoutOffline = 1.0;
        config.heartbeatsParaRecuperar = 1;
        PrintFlow sistema(config);
        sistema.iniciar();
        const int idWorker = sistema.adicionarWorker("worker-1");
        sistema.simularFalhaDoWorker(idWorker);
        const bool caiu = esperarAte([&] { return contagem(sistema.foto(0), TipoEvento::WORKER_OFFLINE) == 1; });
        sistema.relogio().dormir(5.0);  // ~25 verificações de saúde sem nenhum heartbeat
        FotoSistema foto = sistema.foto(0);
        v.verificar(caiu && contagem(foto, TipoEvento::WORKER_RECUPERANDO) == 0 &&
                        foto.workers[0].estado == EstadoWorker::OFFLINE,
                    "sem heartbeat, o worker continuou OFFLINE");
        sistema.recuperarWorker(idWorker);
        v.verificar(esperarAte([&] { return sistema.foto(0).workers[0].estado == EstadoWorker::ONLINE; }),
                    "quando ele volta a responder, recupera normalmente");
        sistema.encerrar();
    }
}

// =============================================================================
// 22 — Dead Letter Queue com reenvios simultâneos
// =============================================================================
void cenario22(Verificacao& v) {
    {
        v.passo("Parte A: 8 threads reenviam o MESMO trabalho ao mesmo tempo");
        auto b = std::make_shared<BancadaDoSpooler>(10, 1.0);
        const int id = b->criarNaDLQ();
        b->vagaReservada.fechar();
        std::vector<Tarefa> tarefas;
        AbreNoFim abre{b};
        for (int i = 0; i < 8; i++) tarefas.push_back(reenviarEmOutraThread(b, id));
        v.verificar(b->vagaReservada.esperarParadas(8), "as 8 chamadas têm uma vaga reservada cada");
        conferirEstado(v, *b, "todas prontas para inserir", {2, 0, 0, 0, 0});
        b->vagaReservada.abrir();
        v.verificar(concluirTodas(tarefas), "as 8 terminaram");
        const FotoSpooler foto = b->spooler.foto();
        v.verificar(b->reenviados == 1 && b->reenviosRecusados == 7 && foto.fila.size() == 1 && foto.dlq.empty(),
                    "só 1 reenvio deu certo; o trabalho está uma única vez na fila");
        v.verificar(foto.fila.size() == 1 && foto.fila[0].falhas == 0 && foto.fila[0].estado == EstadoTrabalho::PRONTO,
                    "ele voltou como PRONTO e com as falhas zeradas");
        conferirEstado(v, *b, "as outras 7 vagas foram devolvidas", {9, 0, 0, 0, 1});
    }
    {
        v.passo("Parte B: o spool está cheio na hora do reenvio");
        BancadaDoSpooler b(1, 1.0);
        const int id = b.criarNaDLQ();
        b.ocuparVagas(1);
        std::string erro;
        const bool primeiro = b.spooler.reenviarDaDLQ(id, erro);
        v.verificar(!primeiro && erro.find("spool cheio") != std::string::npos && b.spooler.foto().dlq.size() == 1,
                    "recusado com o motivo \"" + erro + "\" e preservado na DLQ");
        conferirEstado(v, b, "nenhuma vaga foi perdida na recusa", {0, 0, 0, 0, 1});
        std::optional<TrabalhoImpressao> trabalho = b.spooler.retirarProximoTrabalho(PoliticaEscalonamento::FIFO, "Teste");
        if (trabalho.has_value()) {
            trabalho->paginasRestantes = 0;
            b.spooler.concluirTrabalho(std::move(*trabalho));
        }
        v.verificar(b.spooler.reenviarDaDLQ(id, erro) && b.spooler.foto().dlq.empty(), "com a vaga livre, o reenvio funcionou");
        conferirEstado(v, b, "no fim", {0, 0, 0, 0, 1});
    }
    {
        v.passo("Parte C: 6 trabalhos na DLQ, 6 reenvios simultâneos e só 3 vagas");
        auto b = std::make_shared<BancadaDoSpooler>(3, 1.0);
        std::set<int> esperados;
        for (int i = 0; i < 6; i++) esperados.insert(b->criarNaDLQ());
        b->vagaReservada.fechar();
        std::vector<Tarefa> tarefas;
        AbreNoFim abre{b};
        for (int id : esperados) tarefas.push_back(reenviarEmOutraThread(b, id));
        v.verificar(b->vagaReservada.esperarParadas(3) && esperarAte([&] { return b->reenviosRecusados == 3; }),
                    "3 chamadas reservaram vaga e as outras 3 foram recusadas");
        b->vagaReservada.abrir();
        v.verificar(concluirTodas(tarefas), "as 6 terminaram");
        conferirEstado(v, *b, "no fim", {0, 0, 0, 0, 3});
        const FotoSpooler foto = b->spooler.foto();
        std::set<int> encontrados;
        for (const TrabalhoImpressao& t : foto.fila) encontrados.insert(t.id);
        for (const TrabalhoImpressao& t : foto.dlq) encontrados.insert(t.id);
        v.verificar(foto.fila.size() == 3 && foto.dlq.size() == 3 && encontrados == esperados,
                    "3 na fila + 3 na DLQ = os mesmos 6 trabalhos, sem perda nem repetição");
    }
}

// =============================================================================
// 23 — Validação das entradas
// =============================================================================
void cenario23(Verificacao& v) {
    const double NAN_ = std::numeric_limits<double>::quiet_NaN();
    const double INFINITO = std::numeric_limits<double>::infinity();

    v.passo("Configuração: aceita os dois limites de cada campo e recusa abaixo, acima, NaN e infinito");
    struct CampoReal {
        std::string nome;
        double Configuracao::*campo;
        double minimo, maximo;
    };
    const CampoReal reais[] = {
        {"msReaisPorSegundoSimulado", &Configuracao::msReaisPorSegundoSimulado, limites::RELOGIO_MINIMO, limites::RELOGIO_MAXIMO},
        {"esperaMaximaPorVaga", &Configuracao::esperaMaximaPorVaga, 0.0, limites::DURACAO_MAXIMA},
        {"intervaloHeartbeat", &Configuracao::intervaloHeartbeat, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"limiteDegradado", &Configuracao::limiteDegradado, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"timeoutOffline", &Configuracao::timeoutOffline, limites::DURACAO_MINIMA, limites::DURACAO_MAXIMA},
        {"intervaloExportacao", &Configuracao::intervaloExportacao, limites::EXPORTACAO_MINIMA, limites::EXPORTACAO_MAXIMA},
    };
    for (const CampoReal& c : reais) {
        auto erroCom = [&](double valor) {
            Configuracao config;
            config.*(c.campo) = valor;
            return validarConfiguracao(config);
        };
        bool ok = erroCom(c.minimo).empty() && erroCom(c.maximo).empty();
        for (double invalido : {c.minimo - 0.0005, -5.0, c.maximo * 1.001, NAN_, INFINITO, -INFINITO}) {
            const std::string erro = erroCom(invalido);
            // A mensagem precisa dizer o campo, o valor recebido e a faixa.
            ok = ok && erro.find(c.nome) != std::string::npos && erro.find(textoDoNumero(invalido)) != std::string::npos &&
                 erro.find(textoDoNumero(c.maximo)) != std::string::npos;
        }
        v.verificar(ok, c.nome + ": de " + textoDoNumero(c.minimo) + " a " + textoDoNumero(c.maximo));
    }
    struct CampoInteiro {
        std::string nome;
        int Configuracao::*campo;
        int maximo;
    };
    const CampoInteiro inteiros[] = {
        {"capacidadeDoSpool", &Configuracao::capacidadeDoSpool, limites::CAPACIDADE_MAXIMA},
        {"heartbeatsParaRecuperar", &Configuracao::heartbeatsParaRecuperar, limites::HEARTBEATS_MAXIMO},
        {"maximoDeEventosGuardados", &Configuracao::maximoDeEventosGuardados, limites::EVENTOS_GUARDADOS_MAXIMO},
    };
    for (const CampoInteiro& c : inteiros) {
        auto erroCom = [&](int valor) {
            Configuracao config;
            config.*(c.campo) = valor;
            return validarConfiguracao(config);
        };
        bool ok = erroCom(1).empty() && erroCom(c.maximo).empty();
        for (int invalido : {0, -1, c.maximo + 1, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()}) {
            const std::string erro = erroCom(invalido);
            ok = ok && erro.find(c.nome) != std::string::npos && erro.find(std::to_string(invalido)) != std::string::npos;
        }
        v.verificar(ok, c.nome + ": de 1 a " + std::to_string(c.maximo));
    }
    Configuracao semLimite;
    semLimite.limiteDeFalhas = -1;
    v.verificar(validarConfiguracao(semLimite).empty(), "limiteDeFalhas negativo continua aceito (\"sem limite\")");
    bool lancou = false;
    try {
        Configuracao invalida;
        invalida.msReaisPorSegundoSimulado = NAN_;
        PrintFlow sistema(invalida);
    } catch (const std::invalid_argument&) {
        lancou = true;
    }
    v.verificar(lancou, "o núcleo não chega a ser criado com uma configuração inválida");

    v.passo("Leitura de números digitados (opções da CLI e comandos do terminal)");
    bool ok = true;
    for (const char* texto : {"", " ", "1.5", "10abc", "abc", "1e3", "2147483648", "-2147483649", "0x10", "+-5", "--5", "5 ",
                              " 5", "nan", "inf"}) {
        int valor = 77;
        ok = ok && !lerInteiroEstrito(texto, valor) && valor == 77;
    }
    v.verificar(ok, "inteiros: recusa frações, sobras, hexadecimal, espaços e estouro, sem mudar o valor anterior");
    int inteiro = 0;
    ok = lerInteiroEstrito("2147483647", inteiro) && inteiro == 2147483647;
    ok = ok && lerInteiroEstrito("-5", inteiro) && inteiro == -5;
    ok = ok && lerInteiroEstrito("+5", inteiro) && inteiro == 5;
    v.verificar(ok, "inteiros: aceita 2147483647, -5 e +5");
    ok = true;
    for (const char* texto : {"", " ", "nan", "inf", "-inf", "infinity", "1e999", "1.5abc", "0x10", "1,5", " 1", "1 ", "--1", ".", "e5"}) {
        double valor = 77.0;
        ok = ok && !lerRealEstrito(texto, valor) && valor == 77.0;
    }
    v.verificar(ok, "reais: recusa NaN, infinito, estouro, sobras, hexadecimal e espaços");
    double real = 0.0;
    ok = lerRealEstrito("1.5", real) && real == 1.5;
    ok = ok && lerRealEstrito("1e3", real) && real == 1000.0;
    ok = ok && lerRealEstrito("-2", real) && real == -2.0;
    v.verificar(ok, "reais: aceita 1.5, 1e3 e -2 (a faixa é conferida depois)");

    v.passo("Pedidos, impressoras e carga");
    PrintFlow sistema(configuracaoDeTeste(20.0));
    sistema.iniciar();
    const std::string nomeNoLimite(limites::TAMANHO_DO_TEXTO, 'a');
    const PedidoDeImpressao invalidos[] = {
        {"a.pdf", 0}, {"a.pdf", -1}, {"a.pdf", limites::PAGINAS_POR_TRABALHO + 1},
        {"a.pdf", 1, -5.0}, {"a.pdf", 1, NAN_}, {"a.pdf", 1, INFINITO}, {"a.pdf", 1, limites::DURACAO_MAXIMA * 2},
        {nomeNoLimite + "a", 1}, {"linha\nfalsa", 1},
    };
    ok = true;
    for (const PedidoDeImpressao& pedido : invalidos) {
        const std::vector<PedidoDeImpressao> pedidos = {{"valido.pdf", 1}, pedido};
        std::string erro;
        const int id = sistema.criarProcesso("P", pedidos, &erro);
        ok = id == 0 && erro.find("pedido 2") != std::string::npos && ok;
    }
    v.verificar(ok && sistema.foto(0).processos.empty(),
                "pedidos inválidos (páginas, intervalo negativo/NaN/infinito, nome) são recusados antes de criar a thread");
    ok = validarPedido({nomeNoLimite, limites::PAGINAS_POR_TRABALHO, limites::DURACAO_MAXIMA}).empty() &&
         validarPedido({"a.pdf", 1, 0.0}).empty() &&
         validarProcesso("P", std::vector<PedidoDeImpressao>(limites::PEDIDOS_POR_PROCESSO, {"a.pdf", 1})).empty() &&
         !validarProcesso("P", std::vector<PedidoDeImpressao>(limites::PEDIDOS_POR_PROCESSO + 1, {"a.pdf", 1})).empty();
    v.verificar(ok, "os valores exatamente nos limites são aceitos");
    ok = true;
    for (double velocidade : {0.0, -1.0, NAN_, INFINITO, limites::VELOCIDADE_MAXIMA * 2}) {
        ok = ok && sistema.adicionarImpressora("X", velocidade) == 0;
    }
    v.verificar(ok && sistema.foto(0).workers.empty(), "velocidade inválida é recusada e não cria worker por engano");
    ok = validarCarga(1, 1, 1).empty() &&
         validarCarga(limites::CARGA_PROCESSOS, limites::CARGA_TRABALHOS, limites::CARGA_PAGINAS).empty() &&
         !validarCarga(limites::CARGA_PROCESSOS + 1, 1, 1).empty() && !validarCarga(1, limites::CARGA_TRABALHOS + 1, 1).empty() &&
         !validarCarga(1, 1, limites::CARGA_PAGINAS + 1).empty() && !validarCarga(0, 1, 1).empty() &&
         !validarCarga(1, -1, 1).empty();
    v.verificar(ok, "carga: até " + std::to_string(limites::CARGA_PROCESSOS) + " processos x " +
                        std::to_string(limites::CARGA_TRABALHOS) + " trabalhos x " +
                        std::to_string(limites::CARGA_PAGINAS) + " páginas (CLI e GUI)");
    sistema.encerrar();

    v.passo("Relógio: durações absurdas não causam comportamento indefinido");
    const Relogio relogio(100.0);
    const auto zero = std::chrono::steady_clock::duration::zero();
    v.verificar(relogio.paraDuracaoReal(NAN_) == zero && relogio.paraDuracaoReal(-5.0) == zero &&
                    relogio.paraDuracaoReal(INFINITO) == relogio.paraDuracaoReal(1e300) &&
                    relogio.paraDuracaoReal(1e300) == std::chrono::hours(24 * 365) &&
                    relogio.paraDuracaoReal(2.0) == std::chrono::milliseconds(200),
                "NaN e negativo viram 0, valores enormes param em 1 ano e 2 s continuam valendo 200 ms");
}

// =============================================================================
// 24 — Observabilidade: log e exportação Prometheus
// =============================================================================
namespace arquivos = std::filesystem;

// Pasta temporária exclusiva, apagada no fim.
struct PastaTemporaria {
    PastaTemporaria()
        : caminho(arquivos::temp_directory_path() /
                  ("printflow_teste_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()))) {
        arquivos::create_directories(caminho);
    }
    ~PastaTemporaria() {
        std::error_code ignorado;
        arquivos::remove_all(caminho, ignorado);
    }
    std::string arquivo(const std::string& nome) const { return (caminho / nome).string(); }
    int temporariosEsquecidos() const {
        int total = 0;
        for (const auto& item : arquivos::directory_iterator(caminho)) total += item.path().extension() == ".tmp" ? 1 : 0;
        return total;
    }
    const arquivos::path caminho;
};

std::string lerArquivo(const std::string& caminho) {
    std::ifstream entrada(caminho);
    return std::string(std::istreambuf_iterator<char>(entrada), std::istreambuf_iterator<char>());
}

bool exportacaoCompleta(const std::string& texto) {
    return texto.rfind("# HELP printflow_jobs_received_total", 0) == 0 && texto.back() == '\n' &&
           texto.find("# TYPE printflow_printer_pages_printed_total counter\n") != std::string::npos;
}

void cenario24(Verificacao& v) {
    PastaTemporaria pasta;
    {
        v.passo("Parte A: log ou Prometheus numa pasta que não existe");
        for (bool testarLog : {true, false}) {
            Configuracao config = configuracaoDeTeste(20.0);
            (testarLog ? config.arquivoDeLog : config.arquivoPrometheus) = pasta.arquivo("nao_existe/arquivo.txt");
            PrintFlow sistema(config);
            std::string erro;
            const bool iniciou = sistema.iniciar(&erro);
            v.verificar(!iniciou && erro.find("nao_existe") != std::string::npos && contagem(sistema.foto(0), TipoEvento::SISTEMA) == 0,
                        std::string(testarLog ? "log" : "Prometheus") + ": iniciar() falha, explica o motivo e não inicia nada");
            if (testarLog) {
                v.verificar(!PrintFlow::podeIniciar(config, erro) && !erro.empty(),
                            "podeIniciar() (usado pela GUI) detecta o mesmo problema");
            }
            sistema.encerrar();
        }
    }
    {
        v.passo("Parte B: log válido");
        Configuracao config = configuracaoDeTeste(20.0);
        config.arquivoDeLog = pasta.arquivo("eventos.log");
        PrintFlow sistema(config);
        const bool iniciou = sistema.iniciar();
        sistema.adicionarWorker("worker-1");
        sistema.encerrar();
        const std::string texto = lerArquivo(config.arquivoDeLog);
        const auto linhas = std::count(texto.begin(), texto.end(), '\n');
        v.verificar(iniciou && linhas == static_cast<long>(sistema.foto(1000).eventos.size()) &&
                        texto.find("encerrado: todas as threads terminaram") != std::string::npos &&
                        sistema.monitoramento().falhasDeGravacaoNoLog() == 0,
                    "todos os " + std::to_string(linhas) + " eventos foram gravados, um por linha");
    }
    {
        v.passo("Parte C: quando a exportação falha, o que existia antes é preservado");
        PrintFlow sistema(configuracaoDeTeste(20.0));
        sistema.iniciar();
        std::string erro;
        v.verificar(!sistema.exportarPrometheus(pasta.arquivo("nao_existe/m.prom"), &erro) && !erro.empty(),
                    "pasta inexistente: falha com mensagem");
        const std::string destinoPasta = pasta.arquivo("destino_e_pasta");
        arquivos::create_directories(arquivos::path(destinoPasta) / "conteudo");
        erro.clear();
        v.verificar(!sistema.exportarPrometheus(destinoPasta, &erro) && !erro.empty() &&
                        arquivos::is_directory(arquivos::path(destinoPasta) / "conteudo"),
                    "destino impossível de substituir: falha com mensagem e nada é destruído");

        const std::string emUso = pasta.arquivo("em_uso.prom");
        std::ofstream(emUso) << "conteudo anterior";
        bool exportou = false;
        {
            std::ifstream aberto(emUso);  // no Windows, um arquivo aberto assim não pode ser substituído
            exportou = sistema.exportarPrometheus(emUso);
        }
        const std::string depois = lerArquivo(emUso);
        v.verificar(exportou ? exportacaoCompleta(depois) : depois == "conteudo anterior",
                    exportou ? "destino aberto por outro programa: o SO permitiu a troca e o arquivo está completo"
                             : "destino aberto por outro programa: a troca falhou e o conteúdo anterior continua lá");
        v.verificar(sistema.exportarPrometheus(emUso) && exportacaoCompleta(lerArquivo(emUso)),
                    "com o arquivo livre, a exportação substitui o conteúdo");
        v.verificar(pasta.temporariosEsquecidos() == 0, "nenhum arquivo temporário ficou para trás");
        sistema.encerrar();
    }
    {
        v.passo("Parte D: 8 threads exportam 25 vezes cada para o MESMO arquivo");
        auto sistema = std::make_shared<PrintFlow>(configuracaoDeTeste(20.0));
        sistema->iniciar();
        auto falhas = std::make_shared<std::atomic<int>>(0);
        const std::string destino = pasta.arquivo("concorrente.prom");
        std::vector<Tarefa> tarefas;
        for (int i = 0; i < 8; i++) {
            tarefas.emplace_back([sistema, falhas, destino] {
                for (int k = 0; k < 25; k++) {
                    if (!sistema->exportarPrometheus(destino)) (*falhas)++;
                }
            });
        }
        const bool terminaram = concluirTodas(tarefas);
        v.verificar(terminaram && *falhas == 0 && exportacaoCompleta(lerArquivo(destino)) && pasta.temporariosEsquecidos() == 0,
                    "200 exportações, " + std::to_string(falhas->load()) + " falha(s), arquivo final completo e sem temporários");
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        v.verificar(encerramento.concluir(), "o sistema encerrou normalmente");
    }
    {
        v.passo("Parte E: encerrar com a exportação periódica a todo vapor (a cada 1 ms)");
        Configuracao config = configuracaoDeTeste(5.0);
        config.arquivoPrometheus = pasta.arquivo("periodico.prom");
        config.intervaloExportacao = 0.001;
        auto sistema = std::make_shared<PrintFlow>(config);
        const bool iniciou = sistema->iniciar();
        sistema->adicionarImpressora("A", 100.0);
        sistema->criarProcesso("P1", std::vector<PedidoDeImpressao>(20, {"doc.pdf", 2}));
        const bool concluiu = sistema->spooler().aguardarConcluidos(20, 2000.0);
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        const bool encerrou = encerramento.concluir();
        const std::string texto = lerArquivo(config.arquivoPrometheus);
        v.verificar(iniciou && concluiu && encerrou && exportacaoCompleta(texto) &&
                        texto.find("\nprintflow_jobs_completed_total 20\n") != std::string::npos,
                    "o último arquivo está completo e tem o resultado final (20 concluídos)");
        v.verificar(pasta.temporariosEsquecidos() == 0, "nenhum arquivo temporário ficou para trás");
    }
    {
        v.passo("Parte F: falhas periódicas são contadas sem inundar o log, e a recuperação é avisada");
        Configuracao config = configuracaoDeTeste(20.0);
        config.arquivoPrometheus = pasta.arquivo("instavel.prom");
        config.intervaloExportacao = 0.005;
        config.maximoDeEventosGuardados = 1000;
        auto sistema = std::make_shared<PrintFlow>(config);
        sistema->iniciar();
        // Troca o arquivo por uma PASTA de mesmo nome: a partir daí nenhuma exportação consegue substituí-la.
        const bool bloqueou = esperarAte([&] {
            std::error_code ignorado;
            arquivos::remove(config.arquivoPrometheus, ignorado);
            arquivos::create_directory(config.arquivoPrometheus, ignorado);
            return arquivos::is_directory(config.arquivoPrometheus, ignorado);
        });
        const long long antes = sistema->falhasDeExportacao();
        const bool falhou = esperarAte([&] { return sistema->falhasDeExportacao() >= antes + 5; });
        const int avisosDeFalha = quantosEventos(sistema->foto(1000).eventos, "falha na exportação");
        const int avisosDeVolta = quantosEventos(sistema->foto(1000).eventos, "voltou a funcionar");
        v.verificar(bloqueou && falhou && avisosDeFalha == avisosDeVolta + 1,
                    std::to_string(sistema->falhasDeExportacao()) + " falhas contadas, só o início de cada sequência virou evento");
        std::error_code ignorado;
        arquivos::remove(config.arquivoPrometheus, ignorado);
        const bool voltou = esperarAte([&] {
            return quantosEventos(sistema->foto(1000).eventos, "voltou a funcionar") == avisosDeVolta + 1;
        });
        // Como o arquivo é trocado a cada 5 ms, uma leitura isolada pode cair
        // justamente durante a troca (no Windows ela nem abre). Por isso tentamos de novo.
        const bool leu = esperarAte([&] { return exportacaoCompleta(lerArquivo(config.arquivoPrometheus)); });
        v.verificar(voltou && leu, "quando o problema acaba, a exportação volta e isso é registrado");
        Tarefa encerramento([sistema] { sistema->encerrar(); });
        v.verificar(encerramento.concluir() && pasta.temporariosEsquecidos() == 0,
                    "o sistema encerrou e não deixou arquivos temporários");
    }
}

// =============================================================================
// 25 — FIFO e SJF com empates
// =============================================================================
void cenario25(Verificacao& v) {
    v.passo("Qual trabalho sai primeiro");
    auto idsNaOrdem = [](PoliticaEscalonamento politica) {
        BancadaDoSpooler b(10, 1.0);
        for (int paginas : {5, 3, 8, 3, 5}) b.spooler.enviarTrabalho(1, "P1", "doc.pdf", paginas);
        std::vector<int> ids;
        while (std::optional<TrabalhoImpressao> t = b.spooler.retirarProximoTrabalho(politica, "Teste")) ids.push_back(t->id);
        return ids;
    };
    v.info("páginas, por ordem de chegada: J1=5  J2=3  J3=8  J4=3  J5=5");
    v.verificar(idsNaOrdem(PoliticaEscalonamento::FIFO) == std::vector<int>{1, 2, 3, 4, 5},
                "FIFO: J1 J2 J3 J4 J5 (as páginas não importam)");
    v.verificar(idsNaOrdem(PoliticaEscalonamento::SJF_EXPERIMENTAL) == std::vector<int>{2, 4, 1, 5, 3},
                "SJF: J2 J4 J1 J5 J3 (nos empates, quem chegou primeiro)");

    v.passo("Qual impressora recebe o trabalho");
    v.verificar(Escalonador::escolherImpressora({{3, 2.0}, {1, 2.0}, {2, 1.0}}) == 1,
                "empate de velocidade: a de menor id, mesmo fora de ordem na lista");
    v.verificar(Escalonador::escolherImpressora({{1, 1.0}, {2, 4.0}, {3, 4.0}}) == 1,
                "a mais rápida vence; entre as duas mais rápidas, a de menor id");
}

// =============================================================================
// Catálogo
// =============================================================================
struct Cenario {
    int numero;
    const char* titulo;
    const char* conceitos;
    void (*executar)(Verificacao&);
};

const std::vector<Cenario>& catalogo() {
    static const std::vector<Cenario> todos = {
        {1, "Impressão normal", "ciclo PRONTO/IMPRIMINDO/CONCLUIDO, relógio simulado", cenario01},
        {2, "Múltiplos processos", "threads produtoras, exclusão mútua na fila, FIFO", cenario02},
        {3, "Múltiplas impressoras", "fila única compartilhada, consumidores concorrentes", cenario03},
        {4, "Impressora mais rápida", "regra de escolha da impressora sem quebrar FIFO", cenario04},
        {5, "Adicionar impressora rodando", "gerenciamento dinâmico, variável de condição", cenario05},
        {6, "Remover impressora livre", "ciclo de vida de thread (join antes de destruir)", cenario06},
        {7, "Remover impressora ocupada", "interrupção, volta a PRONTO, checkpoint por página", cenario07},
        {8, "Todas as impressoras indisponíveis", "trabalhos esperam sem perda, sem busy waiting", cenario08},
        {9, "Recuperação da fila", "o escalonador acorda quando surge impressora", cenario09},
        {10, "Falha de worker", "heartbeat, timeout, DEGRADED/OFFLINE/RECOVERING", cenario10},
        {11, "Sobrecarga", "backpressure com o semáforo 'vagas' (rejeitar x esperar)", cenario11},
        {12, "Dead Letter Queue", "limite de falhas, DLQ, reenvio manual", cenario12},
        {13, "Concorrência (estresse)", "muitos produtores e consumidores, ausência de deadlock", cenario13},
        {14, "Encerramento seguro", "acordar threads bloqueadas e fazer join", cenario14},
        {15, "Checkpoint (determinístico)", "FIFO, espera/retorno/tempo total exatos", cenario15},
        {16, "Checkpoint (threads reais)", "a implementação concorrente segue as regras", cenario16},
        {17, "Encerramento com spool cheio", "8 produtores bloqueados, valor real do semáforo", cenario17},
        {18, "Janelas críticas do encerramento", "corte atômico, envio e reenvio em andamento", cenario18},
        {19, "Encerramento sob carga", "tudo ao mesmo tempo, sem perda nem duplicação", cenario19},
        {20, "Ciclo de vida das threads", "remoção x encerramento, encerrar() simultâneo", cenario20},
        {21, "Falhas e remoções concorrentes", "falha não se perde, conclusão x remoção", cenario21},
        {22, "DLQ concorrente", "reenvio simultâneo e spool cheio", cenario22},
        {23, "Validação das entradas", "limites, NaN, infinito, estouro e frações", cenario23},
        {24, "Log e Prometheus", "substituição segura do arquivo e erros visíveis", cenario24},
        {25, "Desempates de FIFO e SJF", "ordem dos trabalhos e escolha da impressora", cenario25},
    };
    return todos;
}

}  // namespace

// =============================================================================
// Interface pública
// =============================================================================
std::vector<InfoDoCenario> informacoes() {
    std::vector<InfoDoCenario> lista;
    for (const Cenario& c : catalogo()) lista.push_back({c.numero, c.titulo, c.conceitos});
    return lista;
}

int quantidade() { return static_cast<int>(catalogo().size()); }

void listar(std::ostream& saida) {
    saida << '\n' << cor(cores::NEGRITO, " CENÁRIOS DE TESTE E DEMONSTRAÇÃO") << '\n';
    for (const Cenario& c : catalogo()) {
        saida << "  " << painel::ajustar(std::to_string(c.numero), 3, true) << "  "
              << painel::ajustar(c.titulo, 36) << cor(cores::CINZA, c.conceitos) << '\n';
    }
    saida << cor(cores::CINZA, "  use: cenario <n>   ou   testes (todos)") << '\n';
}

bool executar(int numero) {
    const Cenario* escolhido = nullptr;
    for (const Cenario& c : catalogo()) {
        if (c.numero == numero) escolhido = &c;
    }
    if (escolhido == nullptr) {
        painel::imprimirLinha(cor(cores::VERMELHO, " Cenário " + std::to_string(numero) + " não existe."));
        return false;
    }

    std::string faixa;
    for (int i = 0; i < 96; i++) faixa += "═";
    painel::imprimirLinha("\n" + cor(cores::AZUL, faixa));
    painel::imprimirLinha(cor(cores::NEGRITO, " CENÁRIO " + std::to_string(escolhido->numero) + " · " + escolhido->titulo));
    painel::imprimirLinha(cor(cores::CINZA, " Conceitos: " + std::string(escolhido->conceitos)));
    painel::imprimirLinha(cor(cores::AZUL, faixa));

    Verificacao verificacao;
    auto inicio = std::chrono::steady_clock::now();
    try {
        escolhido->executar(verificacao);
    } catch (const std::exception& erro) {
        verificacao.verificar(false, std::string("exceção inesperada: ") + erro.what());
    }
    double segundosReais = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();

    bool passou = verificacao.passou();
    std::string resumo = std::to_string(verificacao.aprovadas) + "/" + std::to_string(verificacao.total) +
                         " verificações · " + decimal(segundosReais, 1) + " s reais";
    painel::imprimirLinha("\n " + (passou ? cor(cores::VERDE, "RESULTADO: PASSOU") : cor(cores::VERMELHO, "RESULTADO: FALHOU")) +
                          cor(cores::CINZA, "  (" + resumo + ")"));
    return passou;
}

int executarTodos() {
    std::vector<std::pair<const Cenario*, bool>> resultados;
    for (const Cenario& c : catalogo()) resultados.push_back({&c, executar(c.numero)});

    int falhas = 0;
    painel::imprimirLinha("\n" + cor(cores::NEGRITO, " RESUMO DOS CENÁRIOS"));
    for (const auto& [cenario, passou] : resultados) {
        if (!passou) falhas++;
        painel::imprimirLinha("  " + (passou ? cor(cores::VERDE, "✔") : cor(cores::VERMELHO, "✘")) + " " +
                              painel::ajustar(std::to_string(cenario->numero), 3, true) + "  " + cenario->titulo);
    }
    painel::imprimirLinha(falhas == 0 ? cor(cores::VERDE, "\n Todos os cenários passaram.")
                                      : cor(cores::VERMELHO, "\n " + std::to_string(falhas) + " cenário(s) falharam."));
    return falhas;
}

}  // namespace cenarios
