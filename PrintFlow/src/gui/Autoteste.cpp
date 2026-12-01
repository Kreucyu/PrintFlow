#include "gui/Autoteste.hpp"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QTableView>
#include <QThread>
#include <QTimer>

#include "gui/FormatoGui.hpp"
#include "gui/JanelaPrincipal.hpp"
#include "gui/PonteNucleo.hpp"
#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/Tabela.hpp"
#include "gui/paginas/PaginaDLQ.hpp"
#include "gui/paginas/PaginaDashboard.hpp"
#include "gui/paginas/PaginaEventos.hpp"
#include "gui/paginas/PaginaImpressoras.hpp"
#include "gui/paginas/PaginaSpool.hpp"
#include "gui/paginas/PaginaTestes.hpp"
#include "gui/paginas/PaginaTrabalhos.hpp"
#include "gui/paginas/PaginaWorkers.hpp"
#include "gui/Coletor.hpp"
#include "gui/Historico.hpp"
#include "gui/dialogos/Dialogos.hpp"
#include "interface/Demonstracao.hpp"

namespace {

// =============================================================================
// Ferramentas
// =============================================================================
class RegistroDoTeste {
public:
    explicit RegistroDoTeste(const QString& arquivo) {
        if (!arquivo.isEmpty()) saida.open(arquivo.toStdString(), std::ios::trunc);
    }
    void secao(const std::string& titulo) { escrever("\n== " + titulo + " =="); }
    void info(const std::string& texto) { escrever("     " + texto); }
    void verificar(bool ok, const std::string& descricao) {
        total++;
        if (!ok) falhas++;
        escrever(std::string(ok ? "  [OK]    " : "  [FALHA] ") + descricao);
    }
    void escrever(const std::string& linha) {
        std::cout << linha << std::endl;
        if (saida.is_open()) saida << linha << '\n' << std::flush;
    }
    int total = 0;
    int falhas = 0;

private:
    std::ofstream saida;
};

// Processa eventos da GUI até a condição ficar verdadeira (ou estourar o tempo).
bool esperar(const std::function<bool()>& condicao, int limiteMs) {
    QElapsedTimer relogio;
    relogio.start();
    while (!condicao()) {
        if (relogio.elapsed() > limiteMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return true;
}

// Mede o maior intervalo entre dois "tiques" de 5 ms da thread da GUI.
// Se a GUI ficasse bloqueada, esse intervalo ficaria grande.
class MedidorDeLatencia {
public:
    MedidorDeLatencia() {
        relogio.start();
        QObject::connect(&timer, &QTimer::timeout, [this] {
            qint64 agora = relogio.elapsed();
            maximo = std::max(maximo, agora - ultimo);
            ultimo = agora;
        });
        timer.start(5);
    }
    void zerar() {
        ultimo = relogio.elapsed();
        maximo = 0;
    }
    qint64 maximoMs() const { return maximo; }

private:
    QTimer timer;
    QElapsedTimer relogio;
    qint64 ultimo = 0;
    qint64 maximo = 0;
};

// Tudo o que chegou à thread da GUI pela ponte.
struct Observador {
    PacotePtr ultimo;
    int pacotes = 0;
    std::map<int, std::vector<Evento>> eventosPorSimulacao;
    long long eventosPerdidos = 0;
    std::map<int, std::pair<bool, QString>> resultados;  // idComando -> (ok, mensagem)
    std::vector<int> ordemDeConclusao;
    std::set<QString> textosEmExecucao;
    int maiorPendencia = 0;
};

Configuracao configuracaoRapida() {
    Configuracao config;
    config.msReaisPorSegundoSimulado = 20.0;
    config.intervaloHeartbeat = 0.5;
    config.limiteDegradado = 1.2;
    config.timeoutOffline = 3.0;
    config.heartbeatsParaRecuperar = 2;
    return config;
}

const FotoImpressora* acharImpressora(const PacoteDeEstado& pacote, const std::string& nome) {
    for (const FotoWorker& worker : pacote.foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            if (impressora.nome == nome) return &impressora;
        }
    }
    return nullptr;
}

int contarEventos(const std::vector<Evento>& eventos, TipoEvento tipo) {
    return static_cast<int>(std::count_if(eventos.begin(), eventos.end(), [&](const Evento& e) { return e.tipo == tipo; }));
}

// Comando que adiciona uma impressora e devolve o id na mensagem.
AcaoDeComando adicionar(const std::string& nome, double velocidade) {
    return [nome, velocidade](PrintFlow& sistema) {
        int id = sistema.adicionarImpressora(nome, velocidade);
        return id > 0 ? ResultadoComando::sucesso(QString::number(id)) : ResultadoComando::falha("não adicionou");
    };
}

// Comando que remove uma impressora pelo NOME (o id é procurado na thread do Executor).
AcaoDeComando removerPorNome(const std::string& nome, bool graciosa) {
    return [nome, graciosa](PrintFlow& sistema) {
        for (const FotoWorker& worker : sistema.foto(0).workers) {
            for (const FotoImpressora& impressora : worker.impressoras) {
                if (impressora.nome == nome) {
                    return sistema.removerImpressora(impressora.id, graciosa) ? ResultadoComando::sucesso()
                                                                              : ResultadoComando::falha("não removeu");
                }
            }
        }
        return ResultadoComando::falha("impressora não encontrada");
    };
}

AcaoDeComando criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos) {
    return [nome, pedidos](PrintFlow& sistema) {
        return sistema.criarProcesso(nome, pedidos) > 0 ? ResultadoComando::sucesso() : ResultadoComando::falha("não criou");
    };
}

// =============================================================================
// Testes da ponte (Etapa 2)
// =============================================================================
void testarPonte(RegistroDoTeste& r) {
    PonteNucleo ponte;
    Observador obs;
    MedidorDeLatencia latencia;

    QObject::connect(&ponte, &PonteNucleo::estadoAtualizado, [&](PacotePtr pacote) {
        obs.ultimo = pacote;
        obs.pacotes++;
        auto& lista = obs.eventosPorSimulacao[pacote->idSimulacao];
        lista.insert(lista.end(), pacote->eventosNovos.begin(), pacote->eventosNovos.end());
        obs.eventosPerdidos += pacote->eventosPerdidos;
    });
    QObject::connect(&ponte, &PonteNucleo::comandoConcluido, [&](int id, QString, bool ok, QString mensagem) {
        obs.resultados[id] = {ok, mensagem};
        obs.ordemDeConclusao.push_back(id);
    });
    QObject::connect(&ponte, &PonteNucleo::atividadeMudou, [&](int pendentes, QString emExecucao) {
        obs.maiorPendencia = std::max(obs.maiorPendencia, pendentes);
        if (!emExecucao.isEmpty()) obs.textosEmExecucao.insert(emExecucao);
    });
    auto concluiu = [&](int id) { return obs.resultados.count(id) > 0; };
    auto okDe = [&](int id) { return concluiu(id) && obs.resultados[id].first; };

    // ----- 1. Primeiro pacote ------------------------------------------------------------
    r.secao("Ponte 1: inicialização");
    ponte.iniciar(configuracaoRapida());
    bool chegou = esperar([&] { return obs.ultimo && obs.ultimo->idSimulacao == 1; }, 5000);
    r.verificar(chegou, "a GUI recebeu o primeiro pacote da simulação #1");
    r.verificar(chegou && obs.ultimo->foto.workers.size() == 1 && obs.ultimo->foto.workers[0].nome == "worker-1",
                "o pacote reflete o núcleo real: worker-1 criado pelo Executor");

    // ----- 2. Comando simples -----------------------------------------------------------------
    r.secao("Ponte 2: comando e reflexo no pacote");
    int idA = ponte.enviarComando("Adicionar impressora A", adicionar("A", 2.0));
    r.verificar(idA > 0 && esperar([&] { return concluiu(idA); }, 5000) && okDe(idA), "o comando foi executado no Executor");
    r.verificar(esperar([&] { return obs.ultimo && acharImpressora(*obs.ultimo, "A") != nullptr; }, 3000),
                "a impressora A aparece no pacote seguinte");

    // ----- 3. Dados reais (checkpoint) --------------------------------------------------------
    r.secao("Ponte 3: métricas reais e eventos sem perda");
    ponte.enviarComando("Processo do checkpoint",
                        criarProcesso("Checkpoint", {{"J1", 30}, {"J2", 2}, {"J3", 60}, {"J4", 4}, {"J5", 12}}));
    bool cinco = esperar([&] { return obs.ultimo && obs.ultimo->foto.spooler.concluidos.size() == 5; }, 15000);
    r.verificar(cinco, "os 5 trabalhos aparecem concluídos nos pacotes");
    if (cinco) {
        ResumoDeTempos resumo = calcularResumo(obs.ultimo->foto.spooler.concluidos);
        r.verificar(resumo.esperaMedia == obs.ultimo->metricas.tempos.esperaMedia &&
                        obs.ultimo->metricas.concluidos == 5,
                    "as métricas do pacote são as do núcleo (calcularMetricas)");
        r.info("espera média " + std::to_string(resumo.esperaMedia) + " s (checkpoint: 25,0)");
    }
    esperar([&] { return contarEventos(obs.eventosPorSimulacao[1], TipoEvento::TRABALHO_CONCLUIDO) >= 5; }, 3000);
    r.verificar(contarEventos(obs.eventosPorSimulacao[1], TipoEvento::TRABALHO_CONCLUIDO) == 5 &&
                    contarEventos(obs.eventosPorSimulacao[1], TipoEvento::TRABALHO_RECEBIDO) == 5,
                "a GUI recebeu exatamente 5 eventos RECEBIDO e 5 CONCLUIDO (nenhum perdido ou repetido)");
    bool sequenciaContinua = true;
    const auto& eventos1 = obs.eventosPorSimulacao[1];
    for (size_t i = 1; i < eventos1.size(); i++) {
        if (eventos1[i].sequencia != eventos1[i - 1].sequencia + 1) sequenciaContinua = false;
    }
    r.verificar(sequenciaContinua && obs.eventosPerdidos == 0, "números de sequência dos eventos sem lacunas");

    // ----- 4. Responsividade durante comando demorado ----------------------------------------
    r.secao("Ponte 4: remoção GRACIOSA (demorada) não bloqueia a GUI");
    ponte.enviarComando("Processo longo", criarProcesso("Longo", {{"longo.pdf", 150}}));
    bool imprimindo = esperar([&] {
        const FotoImpressora* a = obs.ultimo ? acharImpressora(*obs.ultimo, "A") : nullptr;
        return a && a->trabalho.has_value() && a->trabalho->nomeArquivo == "longo.pdf";
    }, 5000);
    r.verificar(imprimindo, "a impressora A começou a imprimir longo.pdf (150 pág)");
    int pacotesAntes = obs.pacotes;
    latencia.zerar();
    QElapsedTimer duracao;
    duracao.start();
    int idRemocao = ponte.enviarComando("Remover impressora A (graciosa)", removerPorNome("A", true));
    bool removeu = esperar([&] { return concluiu(idRemocao); }, 30000);
    qint64 msDoComando = duracao.elapsed();
    int pacotesDurante = obs.pacotes - pacotesAntes;
    r.verificar(removeu && okDe(idRemocao), "a remoção graciosa terminou");
    r.info("o comando levou " + std::to_string(msDoComando) + " ms; chegaram " + std::to_string(pacotesDurante) +
           " pacotes nesse tempo; maior travada da GUI: " + std::to_string(latencia.maximoMs()) + " ms");
    r.verificar(msDoComando > 500 && pacotesDurante >= 3, "as fotos continuaram chegando enquanto o Executor esperava");
    r.verificar(latencia.maximoMs() < 200, "a thread da GUI nunca ficou bloqueada (< 200 ms)");
    r.verificar(obs.textosEmExecucao.count("Remover impressora A (graciosa)") == 1,
                "a GUI foi avisada de qual comando estava em execução");
    // A foto é tirada por partes (Spooler, depois impressoras): num pacote isolado
    // um trabalho "em trânsito" pode não aparecer. Por isso esperamos o estado final.
    auto longoConcluidoSemInterrupcao = [&] {
        if (!obs.ultimo) return false;
        for (const TrabalhoImpressao& t : obs.ultimo->foto.spooler.concluidos) {
            if (t.nomeArquivo == "longo.pdf") return t.interrupcoes == 0;
        }
        return false;
    };
    bool graciosaCorreta = esperar([&] {
        return longoConcluidoSemInterrupcao() && acharImpressora(*obs.ultimo, "A") == nullptr;
    }, 3000);
    r.verificar(graciosaCorreta, "graciosa: longo.pdf foi concluído sem interrupção e A saiu do sistema");

    // ----- 5. Ids inválidos ----------------------------------------------------------------------
    r.secao("Ponte 5: pedido inválido");
    int idInvalido = ponte.enviarComando("Remover impressora 999", [](PrintFlow& s) {
        return s.removerImpressora(999, false) ? ResultadoComando::sucesso()
                                               : ResultadoComando::falha("impressora #999 não encontrada");
    });
    r.verificar(esperar([&] { return concluiu(idInvalido); }, 3000) && !obs.resultados[idInvalido].first &&
                    !obs.resultados[idInvalido].second.isEmpty(),
                "o núcleo recusa com segurança e a GUI recebe a mensagem");

    // ----- 6. Rajada de comandos --------------------------------------------------------------
    r.secao("Ponte 6: rajada de 40 comandos mantém a ordem");
    std::vector<int> rajada;
    obs.ordemDeConclusao.clear();
    for (int i = 0; i < 15; i++) rajada.push_back(ponte.enviarComando("add", adicionar("R" + std::to_string(i), 3.0)));
    for (int i = 0; i < 10; i++) {
        rajada.push_back(ponte.enviarComando("carga", criarProcesso("C" + std::to_string(i), {{"c.pdf", 3}, {"d.pdf", 2}})));
    }
    for (int i = 0; i < 15; i++) rajada.push_back(ponte.enviarComando("rm", removerPorNome("R" + std::to_string(i), false)));
    bool todos = esperar([&] { return obs.resultados.count(rajada.back()) > 0; }, 30000);
    bool todosOk = todos && std::all_of(rajada.begin(), rajada.end(), [&](int id) { return okDe(id); });
    r.verificar(todosOk, "os 40 comandos foram executados com sucesso");
    r.verificar(obs.ordemDeConclusao == rajada, "concluídos exatamente na ordem em que foram pedidos (FIFO)");
    r.verificar(ponte.comandosPendentes() == 0, "nenhum comando ficou pendente");
    r.info("maior fila de comandos pendentes vista pela GUI: " + std::to_string(obs.maiorPendencia));

    // ----- 7. Troca de simulação com o sistema ocupado -------------------------------------------
    r.secao("Ponte 7: nova simulação enquanto a anterior trabalha");
    ponte.enviarComando("Impressora B", adicionar("B", 1.0));
    std::vector<PedidoDeImpressao> muitos;
    for (int i = 0; i < 30; i++) muitos.push_back({"m" + std::to_string(i) + ".pdf", 5});
    ponte.enviarComando("Carga grande", criarProcesso("Grande", muitos));
    ponte.novaSimulacao(configuracaoRapida(), false);
    bool trocou = esperar([&] { return obs.ultimo && obs.ultimo->idSimulacao == 2; }, 10000);
    r.verificar(trocou, "a GUI passou a receber pacotes da simulação #2");
    r.verificar(trocou && obs.ultimo->foto.spooler.concluidos.empty() && obs.ultimo->metricas.recebidos == 0,
                "a simulação #2 começa limpa (nada da #1 vazou)");
    bool destruida = esperar([&] { return !ponte.simulacoesCriadas().empty() && ponte.simulacoesCriadas()[0].expired(); }, 5000);
    r.verificar(destruida, "a simulação #1 foi destruída (nenhuma referência sobrou)");

    // ----- 8. Encerrar e tentar usar ----------------------------------------------------------------
    r.secao("Ponte 8: encerrar simulação");
    int idEncerrar = ponte.encerrarSimulacao();
    r.verificar(esperar([&] { return okDe(idEncerrar); }, 10000), "encerramento concluído pelo Executor");
    r.verificar(esperar([&] { return obs.ultimo && obs.ultimo->simulacaoEncerrada; }, 3000),
                "o pacote indica a simulação como encerrada");
    int idDepois = ponte.enviarComando("Adicionar depois de encerrar", adicionar("Z", 1.0));
    r.verificar(esperar([&] { return concluiu(idDepois); }, 3000) && !obs.resultados[idDepois].first,
                "comandos numa simulação encerrada são recusados com mensagem");

    // ----- 9. Nova simulação com demonstração ---------------------------------------------------------
    r.secao("Ponte 9: nova simulação com demonstração");
    ponte.novaSimulacao(configuracaoRapida(), true);
    bool demo = esperar([&] {
        return obs.ultimo && obs.ultimo->idSimulacao == 3 && obs.ultimo->metricas.impressorasAtivas == 3 &&
               obs.ultimo->metricas.concluidos > 0;
    }, 15000);
    r.verificar(demo, "simulação #3 com 2 workers, 3 impressoras e trabalhos sendo concluídos");
    r.verificar(esperar([&] { return ponte.simulacoesCriadas().size() == 3 && ponte.simulacoesCriadas()[1].expired(); }, 5000),
                "a simulação #2 (encerrada) também foi destruída na troca");

    // ----- 10. Finalização com tudo rodando -------------------------------------------------------------
    r.secao("Ponte 10: finalizar com threads ocupadas");
    latencia.zerar();
    QElapsedTimer relogioFinal;
    relogioFinal.start();
    bool concluida = false;
    QObject::connect(&ponte, &PonteNucleo::finalizacaoConcluida, [&] { concluida = true; });
    ponte.finalizar();
    bool terminou = esperar([&] { return concluida; }, 15000);
    r.verificar(terminou, "finalização concluída em " + std::to_string(relogioFinal.elapsed()) + " ms");
    r.verificar(latencia.maximoMs() < 200, "a GUI continuou respondendo durante a finalização (maior travada: " +
                                               std::to_string(latencia.maximoMs()) + " ms)");
    bool todasDestruidas = std::all_of(ponte.simulacoesCriadas().begin(), ponte.simulacoesCriadas().end(),
                                       [](const SimulacaoFraca& s) { return s.expired(); });
    r.verificar(todasDestruidas, "todas as simulações foram destruídas (threads do núcleo terminadas)");
    r.verificar(ponte.enviarComando("depois do fim", adicionar("X", 1.0)) == 0, "depois de finalizar, nenhum comando é aceito");
}

// =============================================================================
// Testes de robustez da ponte: entradas inválidas, troca durante um comando
// demorado, reenvio duplicado e contagem dos eventos perdidos
// =============================================================================
void testarRobustez(RegistroDoTeste& r) {
    // ----- 1. Diálogo "Novo processo" -----------------------------------------------------
    r.secao("Robustez 1: o diálogo \"Novo processo\" usa as mesmas regras da CLI");
    std::vector<PedidoDeImpressao> pedidos;
    r.verificar(dialogos::lerPedidos("a.pdf 3\nb.pdf 5 1,5", pedidos).isEmpty() && pedidos.size() == 2 &&
                    pedidos[1].paginas == 5 && pedidos[1].intervaloAntes == 1.5,
                "aceita páginas inteiras e intervalo com vírgula");
    bool recusouTodos = true;
    for (const char* texto : {"", "a.pdf", "a.pdf 0", "a.pdf -1", "a.pdf 1.5", "a.pdf 99999999999", "a.pdf 100001",
                              "a.pdf 1 -5", "a.pdf 1 nan", "a.pdf 1 inf", "a.pdf 1 1e999", "a.pdf 1 2 3"}) {
        if (dialogos::lerPedidos(texto, pedidos).isEmpty()) {
            recusouTodos = false;
            r.info(std::string("aceitou indevidamente: ") + texto);
        }
    }
    r.verificar(recusouTodos, "recusa páginas e intervalos inválidos, com mensagem");

    PonteNucleo ponte;
    PacotePtr ultimo;
    long long recebidos = 0, perdidos = 0, descartados = 0, ultimaSequencia = 0;
    int simulacaoContada = 0;
    std::map<int, std::pair<bool, QString>> resultados;
    std::vector<int> ordem;
    QObject::connect(&ponte, &PonteNucleo::estadoAtualizado, [&](PacotePtr p) {
        ultimo = p;
        if (p->idSimulacao != simulacaoContada) {
            simulacaoContada = p->idSimulacao;
            recebidos = perdidos = descartados = ultimaSequencia = 0;
        }
        recebidos += static_cast<long long>(p->eventosNovos.size());
        perdidos += p->eventosPerdidos;
        descartados += p->eventosDescartados;
        if (!p->eventosNovos.empty()) ultimaSequencia = p->eventosNovos.back().sequencia;
    });
    QObject::connect(&ponte, &PonteNucleo::comandoConcluido, [&](int id, QString, bool ok, QString mensagem) {
        resultados[id] = {ok, mensagem};
        ordem.push_back(id);
    });
    auto concluiu = [&](int id) { return esperar([&] { return resultados.count(id) > 0; }, 15000); };
    // Espera o comando terminar e só DEPOIS lê a resposta. Não use
    // resultados[id] direto nos argumentos de verificar(): a ordem de avaliação
    // não é definida, e o operador [] criaria uma resposta vazia antes da espera.
    struct Resposta {
        bool chegou = false;
        bool ok = false;
        QString mensagem;
    };
    auto respostaDe = [&](int id) {
        Resposta resposta;
        resposta.chegou = concluiu(id);
        if (resposta.chegou) {
            resposta.ok = resultados[id].first;
            resposta.mensagem = resultados[id].second;
        }
        return resposta;
    };

    // ----- 2. Configuração inválida não derruba a simulação atual -------------------------
    r.secao("Robustez 2: uma nova simulação inválida não derruba a atual");
    ponte.iniciar(configuracaoRapida());
    esperar([&] { return ultimo && ultimo->idSimulacao == 1; }, 5000);
    Configuracao relogioInvalido = configuracaoRapida();
    relogioInvalido.msReaisPorSegundoSimulado = std::numeric_limits<double>::quiet_NaN();
    const Resposta semRelogio = respostaDe(ponte.novaSimulacao(relogioInvalido, false));
    r.verificar(semRelogio.chegou && !semRelogio.ok && semRelogio.mensagem.contains("msReaisPorSegundoSimulado"),
                "relógio NaN recusado: " + semRelogio.mensagem.toStdString());
    Configuracao logInvalido = configuracaoRapida();
    logInvalido.arquivoDeLog = "pasta_que_nao_existe/eventos.log";
    const Resposta semLog = respostaDe(ponte.novaSimulacao(logInvalido, false));
    r.verificar(semLog.chegou && !semLog.ok && semLog.mensagem.contains("pasta_que_nao_existe"),
                "log em pasta inexistente recusado: " + semLog.mensagem.toStdString());
    const Resposta impressora = respostaDe(ponte.enviarComando("Impressora A", adicionar("A", 2.0)));
    r.verificar(impressora.chegou && impressora.ok && ponte.simulacoesCriadas().size() == 1 &&
                    ultimo->idSimulacao == 1 && !ultimo->simulacaoEncerrada,
                "a simulação #1 continua viva e aceitando comandos");

    // ----- 3. Troca de simulação durante um comando demorado ------------------------------
    r.secao("Robustez 3: trocar de simulação durante uma remoção graciosa");
    ponte.enviarComando("Processo longo", criarProcesso("Longo", {{"longo.pdf", 80}}));
    esperar([&] {
        const FotoImpressora* a = ultimo ? acharImpressora(*ultimo, "A") : nullptr;
        return a && a->trabalho.has_value();
    }, 5000);
    MedidorDeLatencia latencia;
    ordem.clear();
    const int idRemocao = ponte.enviarComando("Remover A (graciosa)", removerPorNome("A", true));
    Configuracao poucosEventos = configuracaoRapida();
    poucosEventos.maximoDeEventosGuardados = 50;
    const int idTroca = ponte.novaSimulacao(poucosEventos, false);
    latencia.zerar();
    const Resposta troca = respostaDe(idTroca);
    const Resposta remocao = respostaDe(idRemocao);
    r.verificar(troca.chegou && troca.ok && remocao.chegou && remocao.ok &&
                    ordem == std::vector<int>({idRemocao, idTroca}),
                "a remoção terminou primeiro e só depois a simulação foi trocada (FIFO)");
    r.verificar(latencia.maximoMs() < 200, "a GUI não travou (maior travada: " + std::to_string(latencia.maximoMs()) + " ms)");
    r.verificar(esperar([&] { return ultimo->idSimulacao == 2 && ponte.simulacoesCriadas()[0].expired(); }, 5000),
                "a simulação #2 assumiu e a #1 foi destruída");

    // ----- 4. Eventos perdidos no núcleo x descartados pela GUI ---------------------------
    auto gerarEventos = [](int quantidade) {
        return [quantidade](PrintFlow& sistema) {
            for (int i = 0; i < quantidade; i++) sistema.monitoramento().registrar(TipoEvento::SISTEMA, "teste", "rajada");
            return ResultadoComando::sucesso();
        };
    };
    auto contaFecha = [&] { return ultimaSequencia > 0 && recebidos + perdidos + descartados == ultimaSequencia; };
    r.secao("Robustez 4: nenhum evento some sem ser contado");
    concluiu(ponte.enviarComando("rajada", gerarEventos(2000)));
    esperar([&] { return ultimaSequencia >= 2000; }, 5000);
    r.verificar(contaFecha() && perdidos > 0 && descartados == 0,
                "núcleo guardando só 50 eventos: " + std::to_string(recebidos) + " recebidos + " + std::to_string(perdidos) +
                    " perdidos no NÚCLEO = " + std::to_string(ultimaSequencia));

    Configuracao muitosEventos = configuracaoRapida();
    muitosEventos.maximoDeEventosGuardados = 100000;
    concluiu(ponte.novaSimulacao(muitosEventos, false));
    esperar([&] { return ultimo->idSimulacao == 3; }, 5000);
    const int rajada = static_cast<int>(Coletor::MAXIMO_DE_EVENTOS_ACUMULADOS) * 3;
    concluiu(ponte.enviarComando("rajada grande", gerarEventos(rajada)));
    esperar([&] { return ultimaSequencia >= rajada; }, 10000);
    r.verificar(contaFecha() && perdidos == 0,
                "rajada acima do limite do Coletor: " + std::to_string(recebidos) + " recebidos + " +
                    std::to_string(descartados) + " descartados pela GUI = " + std::to_string(ultimaSequencia));

    // O Coletor sozinho, nesta thread e sem timer: os números são sempre os mesmos.
    auto coletarDe = [](int eventosNoNucleo, int limiteDoNucleo) {
        Configuracao config = configuracaoRapida();
        config.maximoDeEventosGuardados = limiteDoNucleo;
        auto simulacao = std::make_shared<Simulacao>(1, config);
        for (int i = 0; i < eventosNoNucleo; i++) {
            simulacao->sistema.monitoramento().registrar(TipoEvento::SISTEMA, "teste", "rajada");
        }
        std::atomic<bool> guiOcupada{false};
        Coletor coletor(1000, guiOcupada);
        PacotePtr recebido;
        QObject::connect(&coletor, &Coletor::estadoAtualizado, [&](PacotePtr p) { recebido = p; });
        coletor.definirSimulacao(simulacao);  // coleta uma vez, na hora
        return recebido;
    };
    const PacotePtr daGui = coletarDe(rajada, 100000);
    r.verificar(daGui && daGui->eventosDescartados == 10000 && daGui->eventosPerdidos == 0 &&
                    daGui->eventosNovos.size() == Coletor::MAXIMO_DE_EVENTOS_ACUMULADOS,
                "15000 eventos de uma vez: 5000 entregues, 10000 descartados pela GUI e 0 perdidos no núcleo");
    const PacotePtr doNucleo = coletarDe(2000, 50);
    r.verificar(doNucleo && doNucleo->eventosPerdidos == 1950 && doNucleo->eventosDescartados == 0 &&
                    doNucleo->eventosNovos.size() == 50,
                "núcleo guardando só 50 de 2000: 50 entregues, 1950 perdidos no núcleo e 0 descartados pela GUI");
    Historico historico;
    PacoteDeEstado pacote;
    pacote.idSimulacao = 9;
    pacote.eventosPerdidos = 7;
    pacote.eventosDescartados = 4;
    pacote.eventosNovos.resize(Historico::MAXIMO_DE_EVENTOS + 10);
    historico.registrar(pacote);
    r.verificar(historico.eventosPerdidos() == 7 && historico.eventosDescartados() == 14 &&
                    historico.eventos().size() == Historico::MAXIMO_DE_EVENTOS,
                "o histórico separa os perdidos no núcleo (7) dos descartados pela GUI (4 do Coletor + 10 dele)");

    // ----- 5. Reenvio duplicado -----------------------------------------------------------
    r.secao("Robustez 5: dois pedidos para reenviar o mesmo trabalho");
    Configuracao umaFalha = configuracaoRapida();
    umaFalha.limiteDeFalhas = 1;
    concluiu(ponte.novaSimulacao(umaFalha, false));
    concluiu(ponte.enviarComando("Impressora F", adicionar("F", 2.0)));
    ponte.enviarComando("Processo", criarProcesso("P", {{"fragil.pdf", 200}}));
    esperar([&] {
        const FotoImpressora* f = ultimo && ultimo->idSimulacao == 4 ? acharImpressora(*ultimo, "F") : nullptr;
        return f && f->trabalho.has_value();
    }, 5000);
    const FotoImpressora* f = acharImpressora(*ultimo, "F");
    const int idF = f != nullptr ? f->id : 0;
    ponte.enviarComando("Falhar F", [idF](PrintFlow& s) {
        return s.falharImpressora(idF) ? ResultadoComando::sucesso() : ResultadoComando::falha("não falhou");
    });
    const bool foiParaDLQ = esperar([&] { return ultimo->foto.spooler.dlq.size() == 1; }, 5000);
    const int idNaDLQ = foiParaDLQ ? ultimo->foto.spooler.dlq.front().id : 0;
    auto reenviar = [idNaDLQ](PrintFlow& s) {
        std::string erro;
        return s.reenviarDaDLQ(idNaDLQ, erro) ? ResultadoComando::sucesso() : ResultadoComando::falha(qtexto(erro));
    };
    const int idReenvio1 = ponte.enviarComando("Reenviar", reenviar);
    const int idReenvio2 = ponte.enviarComando("Reenviar", reenviar);
    const Resposta reenvio1 = respostaDe(idReenvio1);
    const Resposta reenvio2 = respostaDe(idReenvio2);
    r.verificar(foiParaDLQ && reenvio1.chegou && reenvio1.ok && reenvio2.chegou && !reenvio2.ok &&
                    reenvio2.mensagem.contains("não está na DLQ"),
                "o 1º funcionou e o 2º foi recusado: " + reenvio2.mensagem.toStdString());
    r.verificar(esperar([&] { return ultimo->foto.spooler.dlq.empty() && ultimo->foto.spooler.fila.size() == 1; }, 3000),
                "o trabalho aparece uma única vez na fila");

    // ----- 6. Fechar durante uma remoção graciosa -----------------------------------------
    r.secao("Robustez 6: fechar o programa durante uma remoção graciosa");
    ponte.enviarComando("Reparar F", [idF](PrintFlow& s) {
        return s.repararImpressora(idF) ? ResultadoComando::sucesso() : ResultadoComando::falha("não reparou");
    });
    esperar([&] {
        const FotoImpressora* atual = acharImpressora(*ultimo, "F");
        return atual && atual->trabalho.has_value();
    }, 5000);
    bool finalizada = false;
    QObject::connect(&ponte, &PonteNucleo::finalizacaoConcluida, [&] { finalizada = true; });
    const int idUltima = ponte.enviarComando("Remover F (graciosa)", removerPorNome("F", true));
    latencia.zerar();
    ponte.finalizar();
    r.verificar(esperar([&] { return finalizada; }, 20000) && resultados.count(idUltima) > 0 && resultados[idUltima].first,
                "a remoção pedida antes terminou e só então o programa finalizou");
    r.verificar(latencia.maximoMs() < 200, "a GUI não travou (maior travada: " + std::to_string(latencia.maximoMs()) + " ms)");
    r.verificar(std::all_of(ponte.simulacoesCriadas().begin(), ponte.simulacoesCriadas().end(),
                            [](const SimulacaoFraca& s) { return s.expired(); }),
                "todas as simulações foram destruídas");
}

// =============================================================================
// Testes da janela (Etapa 4): as mesmas ações dos botões, conferidas na tela
// =============================================================================
QString celula(Tabela* tabela, int linha, int coluna) {
    return tabela->visao()->model()->index(linha, coluna).data().toString();
}

const FotoWorker* acharWorker(const PacoteDeEstado& pacote, const std::string& nome) {
    for (const FotoWorker& worker : pacote.foto.workers) {
        if (worker.nome == nome) return &worker;
    }
    return nullptr;
}

size_t totalDeTrabalhos(const PacoteDeEstado& p) {
    return p.foto.spooler.fila.size() + static_cast<size_t>(p.metricas.emExecucao) + p.foto.spooler.concluidos.size() +
           p.foto.spooler.dlq.size();
}

void testarJanela(RegistroDoTeste& r) {
    PonteNucleo ponte;
    JanelaPrincipal janela(ponte);
    PacotePtr ultimo;
    std::map<int, std::pair<bool, QString>> resultados;
    QObject::connect(&ponte, &PonteNucleo::estadoAtualizado, [&](PacotePtr p) { ultimo = p; });
    QObject::connect(&ponte, &PonteNucleo::comandoConcluido,
                     [&](int id, QString, bool ok, QString mensagem) { resultados[id] = {ok, mensagem}; });
    auto ok = [&](int id) { return esperar([&] { return resultados.count(id) > 0; }, 15000) && resultados[id].first; };
    // Espera a PRÓXIMA foto chegar e ser desenhada (as páginas leem da mesma foto).
    auto proximaFoto = [&] {
        PacotePtr anterior = ultimo;
        return esperar([&] { return ultimo && ultimo != anterior; }, 3000);
    };
    MedidorDeLatencia latencia;

    ponte.iniciar(configuracaoRapida());
    janela.resize(1440, 900);
    janela.show();

    // ----- J1. Abertura --------------------------------------------------------------
    r.secao("Janela 1: abertura e saúde inicial");
    r.verificar(janela.quantidadeDePaginas() == 8, "8 páginas: Dashboard, Impressoras, Workers, Spool, Trabalhos, DLQ, Eventos, Testes");
    r.verificar(esperar([&] { return ultimo != nullptr; }, 5000) && proximaFoto(), "a janela recebeu as fotos do núcleo");
    r.verificar(janela.dashboard()->textoDaSaude() == "OFFLINE",
                "sem impressoras, o Dashboard mostra OFFLINE (mesma regra da CLI): " + janela.dashboard()->textoDaSaude().toStdString());

    // ----- J2. Workers e impressoras pelas páginas ------------------------------------------
    r.secao("Janela 2: administrar workers e impressoras pelas páginas");
    r.verificar(ok(janela.workers()->adicionar("worker-2")), "Workers > Adicionar: worker-2 criado");
    esperar([&] { return ultimo && acharWorker(*ultimo, "worker-2") != nullptr; }, 3000);
    const int idWorker1 = acharWorker(*ultimo, "worker-1")->id;
    const int idWorker2 = acharWorker(*ultimo, "worker-2")->id;
    r.verificar(ok(janela.impressoras()->adicionar("Laser-A", 4.0, idWorker1)) &&
                    ok(janela.impressoras()->adicionar("Jato-B", 2.0, idWorker1)) &&
                    ok(janela.impressoras()->adicionar("Matricial-C", 1.0, idWorker2)),
                "Impressoras > Adicionar: três impressoras em dois workers");
    janela.irParaPagina(1);
    r.verificar(proximaFoto() && janela.impressoras()->tabela()->quantidadeDeLinhas() == 3,
                "a tabela de impressoras tem 3 linhas (igual ao núcleo)");
    janela.irParaPagina(2);
    r.verificar(proximaFoto() && janela.workers()->tabela()->quantidadeDeLinhas() == 2, "a tabela de workers tem 2 linhas");

    // ----- J3. Carga e coerência tela × núcleo ---------------------------------------------------
    r.secao("Janela 3: carga e números da tela iguais aos do núcleo");
    r.verificar(ok(janela.trabalhos()->gerarCarga(4, 6, 30)), "Trabalhos > Gerar carga: 4 processos × 6 trabalhos");
    esperar([&] { return ultimo && ultimo->metricas.recebidos == 24; }, 10000);
    janela.irParaPagina(0);
    proximaFoto();
    r.verificar(janela.dashboard()->cartao(0)->valor() == QString::number(ultimo->metricas.recebidos) &&
                    janela.dashboard()->cartao(1)->valor() == QString::number(ultimo->metricas.concluidos),
                "cartões Recebidos/Concluídos = métricas do mesmo pacote (" + janela.dashboard()->cartao(0)->valor().toStdString() +
                    " / " + janela.dashboard()->cartao(1)->valor().toStdString() + ")");
    janela.irParaPagina(4);
    proximaFoto();
    r.verificar(static_cast<size_t>(janela.trabalhos()->tabela()->quantidadeDeLinhas()) == totalDeTrabalhos(*ultimo) &&
                    janela.trabalhos()->tabela()->quantidadeDeLinhas() == 24,
                "Trabalhos mostra os 24 trabalhos, sem repetir (fila + impressoras + concluídos + DLQ)");
    r.verificar(janela.trabalhos()->tabelaDeProcessos()->quantidadeDeLinhas() == 4, "a tabela de processos mostra os 4 produtores");
    janela.irParaPagina(3);
    proximaFoto();
    bool filaCoerente = janela.spool()->tabela()->quantidadeDeLinhas() == static_cast<int>(ultimo->foto.spooler.fila.size());
    if (filaCoerente && !ultimo->foto.spooler.fila.empty()) {
        filaCoerente = celula(janela.spool()->tabela(), 0, 0).contains("próximo") &&
                       celula(janela.spool()->tabela(), 0, 1) == qtrabalho(ultimo->foto.spooler.fila.front().id);
    }
    r.verificar(filaCoerente, "Spool mostra a fila na ordem do núcleo, com o 1º marcado como próximo");
    r.verificar(esperar([&] { return ultimo && ultimo->metricas.concluidos == 24; }, 30000), "os 24 trabalhos foram concluídos");
    janela.irParaPagina(4);
    proximaFoto();
    janela.trabalhos()->filtrar("CONCLUIDO", "");
    int concluidosNaTela = janela.trabalhos()->tabela()->quantidadeDeLinhas();
    janela.trabalhos()->filtrar("", "J7");
    int buscaPorId = janela.trabalhos()->tabela()->quantidadeDeLinhas();
    janela.trabalhos()->filtrar("", "");
    r.verificar(concluidosNaTela == 24 && buscaPorId == 1, "filtro por estado (24 CONCLUIDO) e busca por ID (J7 → 1 linha)");

    // ----- J4. Indicador de comando durante operação demorada -------------------------------------
    r.secao("Janela 4: indicador \"Executando...\" durante a remoção graciosa");
    int idLaser = 0;
    for (const FotoImpressora& i : acharWorker(*ultimo, "worker-1")->impressoras) {
        if (i.nome == "Laser-A") idLaser = i.id;
    }
    janela.trabalhos()->criarProcesso("Longo", {{"manual.pdf", 120}});
    esperar([&] {
        for (const FotoImpressora& i : acharWorker(*ultimo, "worker-1")->impressoras) {
            if (i.id == idLaser && i.trabalho.has_value()) return true;
        }
        return false;
    }, 5000);
    latencia.zerar();
    int idGraciosa = janela.impressoras()->remover(idLaser, true);
    bool viuIndicador = esperar([&] { return janela.indicadorDeComandoVisivel(); }, 2000);
    QString textoVisto = janela.textoDoIndicadorDeComando();
    r.verificar(viuIndicador && textoVisto.contains("Remover impressora"),
                "o indicador apareceu: \"" + textoVisto.toStdString() + "\"");
    r.verificar(ok(idGraciosa), "a remoção graciosa terminou");
    r.verificar(esperar([&] { return !janela.indicadorDeComandoVisivel(); }, 3000) &&
                    janela.ultimaMensagemDeStatus().startsWith("✔"),
                "o indicador sumiu e a barra de status mostra o sucesso");
    r.verificar(latencia.maximoMs() < 250, "a janela não travou durante o comando (maior travada: " +
                                               std::to_string(latencia.maximoMs()) + " ms)");

    // ----- J5. Falha e recuperação de worker na tela --------------------------------------------------
    r.secao("Janela 5: falha e recuperação de worker");
    janela.irParaPagina(2);
    r.verificar(ok(janela.workers()->simularFalha(idWorker2)), "Workers > Simular falha (worker-2)");
    bool ficouOffline = esperar([&] { return ultimo && acharWorker(*ultimo, "worker-2")->estado == EstadoWorker::OFFLINE; }, 10000);
    proximaFoto();
    bool linhaOffline = false;
    for (int linha = 0; linha < janela.workers()->tabela()->quantidadeDeLinhas(); linha++) {
        if (celula(janela.workers()->tabela(), linha, 1) == "worker-2") linhaOffline = celula(janela.workers()->tabela(), linha, 2) == "OFFLINE";
    }
    r.verificar(ficouOffline && linhaOffline, "a tabela mostra worker-2 OFFLINE");
    janela.irParaPagina(0);
    proximaFoto();
    r.verificar(janela.dashboard()->textoDaSaude() == "DEGRADADO", "o Dashboard mostra DEGRADADO");
    r.verificar(ok(janela.workers()->recuperar(idWorker2)) &&
                    esperar([&] { return ultimo && acharWorker(*ultimo, "worker-2")->estado == EstadoWorker::ONLINE; }, 10000),
                "Workers > Recuperar: worker-2 volta a ONLINE");

    // ----- J6. Eventos e filtros --------------------------------------------------------------------------
    r.secao("Janela 6: eventos em tempo real e filtros por categoria");
    janela.irParaPagina(6);
    proximaFoto();
    int falhasNoHistorico = 0;
    for (const Evento& e : janela.historicoDaGui().eventos()) falhasNoHistorico += categoriaDoEvento(e.tipo) == CategoriaEvento::FALHA;
    for (CategoriaEvento c : {CategoriaEvento::TRABALHO, CategoriaEvento::IMPRESSORA, CategoriaEvento::WORKER,
                              CategoriaEvento::RECUPERACAO, CategoriaEvento::PROCESSO, CategoriaEvento::SISTEMA}) {
        janela.eventos()->mostrarCategoria(c, false);
    }
    int falhasNaTela = janela.eventos()->tabela()->quantidadeDeLinhas();
    r.verificar(falhasNoHistorico > 0 && falhasNaTela == falhasNoHistorico,
                "filtro \"Falhas\": " + std::to_string(falhasNaTela) + " linhas = eventos de falha guardados");
    for (CategoriaEvento c : {CategoriaEvento::TRABALHO, CategoriaEvento::IMPRESSORA, CategoriaEvento::WORKER,
                              CategoriaEvento::RECUPERACAO, CategoriaEvento::PROCESSO, CategoriaEvento::SISTEMA}) {
        janela.eventos()->mostrarCategoria(c, true);
    }
    r.verificar(janela.eventos()->tabela()->quantidadeDeLinhas() == static_cast<int>(janela.historicoDaGui().eventos().size()),
                "sem filtro, todos os eventos guardados aparecem");

    // ----- J7. Nova simulação + DLQ e reenvio ----------------------------------------------------------------
    r.secao("Janela 7: nova simulação (limite de falhas = 1), DLQ e reenvio");
    Configuracao umaFalha = configuracaoRapida();
    umaFalha.limiteDeFalhas = 1;
    ponte.novaSimulacao(umaFalha, false);
    bool trocou = esperar([&] { return ultimo && ultimo->idSimulacao == 2 && janela.historicoDaGui().idSimulacao() == 2; }, 10000);
    r.verificar(trocou && janela.historicoDaGui().amostras().size() <= 3, "a janela passou para a simulação #2 e zerou o histórico");
    r.verificar(esperar([&] { return ponte.simulacoesCriadas()[0].expired(); }, 5000), "a simulação #1 foi destruída");
    int idInstavel = 0;
    ok(janela.impressoras()->adicionar("Instavel", 2.0, 0));
    esperar([&] { return ultimo && acharImpressora(*ultimo, "Instavel") != nullptr; }, 3000);
    idInstavel = acharImpressora(*ultimo, "Instavel")->id;
    janela.trabalhos()->criarProcesso("P", {{"fragil.pdf", 40}});
    esperar([&] { const FotoImpressora* i = acharImpressora(*ultimo, "Instavel"); return i && i->trabalho.has_value(); }, 5000);
    r.verificar(ok(janela.impressoras()->simularFalha(idInstavel)), "Impressoras > Simular falha durante a impressão");
    janela.irParaPagina(5);
    r.verificar(esperar([&] { return janela.dlq()->tabela()->quantidadeDeLinhas() == 1; }, 5000),
                "o trabalho aparece na página DLQ (limite de 1 falha)");
    int idNaDLQ = ultimo->foto.spooler.dlq.empty() ? 0 : ultimo->foto.spooler.dlq.front().id;
    r.verificar(!celula(janela.dlq()->tabela(), 0, 7).isEmpty() && ultimo->foto.spooler.dlq.front().entrouNaDLQEm >= 0,
                "a DLQ mostra o motivo e o horário de entrada");
    ok(janela.impressoras()->reparar(idInstavel));
    r.verificar(ok(janela.dlq()->reenviar(idNaDLQ)), "DLQ > Reenviar");
    r.verificar(esperar([&] { return ultimo && ultimo->metricas.concluidos == 1 && ultimo->foto.spooler.dlq.empty(); }, 15000) &&
                    esperar([&] { return janela.dlq()->tabela()->quantidadeDeLinhas() == 0; }, 3000),
                "o trabalho reenviado foi concluído e a DLQ esvaziou na tela");

    // ----- J8. Página de testes (processo separado) ------------------------------------------------------------
    r.secao("Janela 8: página Testes executa um cenário da CLI em outro processo");
    janela.irParaPagina(7);
    bool iniciou = janela.testes()->executar(15);
    r.verificar(iniciou, "o cenário 15 começou (" + janela.testes()->caminhoDoExecutavel().toStdString() + ")");
    r.verificar(iniciou && esperar([&] { return !janela.testes()->executando(); }, 60000) && janela.testes()->resultado(15) == 1,
                "o cenário 15 (checkpoint determinístico) passou e a GUI leu o resultado");

    // ----- J9. Fechamento seguro ----------------------------------------------------------------------------------
    r.secao("Janela 9: fechar a janela com tudo rodando");
    janela.trabalhos()->gerarCarga(5, 10, 40);
    esperar([&] { return ultimo && ultimo->metricas.recebidos > 10; }, 5000);
    latencia.zerar();
    QElapsedTimer relogio;
    relogio.start();
    janela.close();  // o fechamento é adiado até a ponte terminar
    bool fechou = esperar([&] { return ponte.estaFinalizada() && !janela.isVisible(); }, 15000);
    r.verificar(fechou, "a janela fechou depois de encerrar o núcleo (" + std::to_string(relogio.elapsed()) + " ms)");
    r.verificar(latencia.maximoMs() < 250, "a janela não travou durante o encerramento (maior travada: " +
                                               std::to_string(latencia.maximoMs()) + " ms)");
    r.verificar(std::all_of(ponte.simulacoesCriadas().begin(), ponte.simulacoesCriadas().end(),
                            [](const SimulacaoFraca& s) { return s.expired(); }),
                "nenhuma simulação ficou viva (todas as threads do núcleo terminaram)");
}

// =============================================================================
// Capturas de tela: um estado "de apresentação" com dados reais
// =============================================================================
void capturarTelas(RegistroDoTeste& r, const QString& pasta) {
    QDir().mkpath(pasta);
    PonteNucleo ponte;
    JanelaPrincipal janela(ponte);
    PacotePtr ultimo;
    QObject::connect(&ponte, &PonteNucleo::estadoAtualizado, [&](PacotePtr p) { ultimo = p; });

    Configuracao config;  // relógio padrão (1 s = 100 ms), como na apresentação
    config.intervaloHeartbeat = 1.0;
    config.limiteDegradado = 3.0;
    config.timeoutOffline = 8.0;
    config.limiteDeFalhas = 1;  // a queda do worker-2 manda o trabalho dele para a DLQ (para a captura)
    ponte.iniciar(config);
    janela.resize(1440, 900);
    janela.show();
    esperar([&] { return ultimo != nullptr; }, 5000);
    ponte.enviarComando("Demo", [](PrintFlow& s) {
        return montarDemonstracao(s) > 0 ? ResultadoComando::sucesso() : ResultadoComando::falha("demo");
    });
    janela.trabalhos()->gerarCarga(8, 8, 40);
    esperar([&] { return false; }, 3500);  // deixa a simulação andar ~35 s simulados
    int idWorker2 = 0;
    for (const FotoWorker& w : ultimo->foto.workers) {
        if (w.nome == "worker-2") idWorker2 = w.id;
    }
    janela.workers()->simularFalha(idWorker2);
    // Espera o worker-2 cair (OFFLINE): o trabalho dele vai para a DLQ e a fila continua cheia.
    esperar([&] { return ultimo && !ultimo->foto.spooler.dlq.empty(); }, 5000);

    const char* nomes[] = {"01_dashboard", "02_impressoras", "03_workers", "04_spool", "05_trabalhos", "06_dlq",
                           "07_eventos", "08_testes"};
    for (int i = 0; i < janela.quantidadeDePaginas(); i++) {
        janela.irParaPagina(i);
        if (i == 1) janela.impressoras()->tabela()->selecionar(janela.impressoras()->tabela()->visao()->model()->index(0, 0).data().toString());
        if (i == 2) janela.workers()->tabela()->selecionar(QString::number(idWorker2));
        if (i == 5 && ultimo && !ultimo->foto.spooler.dlq.empty()) {
            janela.dlq()->tabela()->selecionar(QString::number(ultimo->foto.spooler.dlq.front().id));
        }
        esperar([&] { return false; }, 400);
        QString arquivo = pasta + "/" + nomes[i] + ".png";
        bool salvo = janela.grab().save(arquivo);
        r.verificar(salvo, std::string("captura salva: ") + arquivo.toStdString());
    }
    janela.close();
    esperar([&] { return ponte.estaFinalizada(); }, 15000);
}

}  // namespace

int executarAutoteste(const QString& pastaDeCapturas, const QString& arquivoDeRelatorio) {
    RegistroDoTeste registro(arquivoDeRelatorio);
    registro.escrever("PrintFlow GUI - autoteste");
    testarPonte(registro);
    testarRobustez(registro);
    testarJanela(registro);
    if (!pastaDeCapturas.isEmpty()) {
        registro.secao("Capturas de tela");
        capturarTelas(registro, pastaDeCapturas);
    }
    registro.escrever("\nRESULTADO: " + std::to_string(registro.total - registro.falhas) + "/" +
                      std::to_string(registro.total) + " verificações passaram");
    return registro.falhas;
}
