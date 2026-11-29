#include "testes/Cenarios.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "interface/Painel.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/PrintFlow.hpp"
#include "simulacao/SimulacaoDeterministica.hpp"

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
