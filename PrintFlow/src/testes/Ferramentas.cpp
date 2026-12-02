// =====================================================================================================
// ARQUIVO: Ferramentas.cpp
//
// O QUE É: a implementação das ferramentas de teste (ver Ferramentas.hpp).
//
// CONCEITOS DE SO:
//   [SO: THREAD] / [SO: JOIN] emParalelo cria N threads e espera todas terminarem (jthread faz o join
//                 sozinho no destrutor).
//   esperarAte usa ESPERA ATIVA com pausas (polling): pergunta "já aconteceu?" a cada 5 ms. No sistema
//   de verdade isso seria desperdício e usamos variáveis de condição; num TESTE é aceitável, porque o
//   teste só OBSERVA o sistema por fora (pela foto) e não pode mexer nas travas dele.
// =====================================================================================================
#include "testes/Ferramentas.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <thread>

#include "interface/Painel.hpp"

using painel::cor;
namespace cores = painel::cores;

namespace cenarios {
namespace {
constexpr std::chrono::seconds LIMITE_DE_ESPERA{20};   // nenhuma espera de teste passa de 20 s reais

// Procura o primeiro item que satisfaz a condição (≈ list.stream().filter(c).findFirst() do Java /
// list.FirstOrDefault(c) do C#). [C++] "template" = função genérica para qualquer tipo de lista.
template <typename Item, typename Condicao>
std::optional<Item> achar(const std::vector<Item>& lista, Condicao condicao) {
    const auto item = std::find_if(lista.begin(), lista.end(), condicao);
    if (item == lista.end()) return std::nullopt;
    return *item;
}
}

void Verificacao::passo(const std::string& texto) {
    painel::imprimirLinha("\n " + cor(cores::CIANO, "▸ " + texto));
}

void Verificacao::info(const std::string& texto) {
    painel::imprimirLinha("     " + cor(cores::CINZA, texto));
}

void Verificacao::verificar(bool condicao, const std::string& descricao) {
    total++;
    if (condicao) aprovadas++;
    const std::string sinal = condicao ? cor(cores::VERDE, "✔ ") : cor(cores::VERMELHO, "✘ ");
    painel::imprimirLinha("   " + sinal + descricao);
}

// [C++] ": PrintFlow(config)" chama o construtor da classe-mãe (≈ super(config) / : base(config)).
SistemaDeTeste::SistemaDeTeste(const Configuracao& config, bool mostrarEventos) : PrintFlow(config) {
    if (mostrarEventos) {
        // [SO: OBSERVABILIDADE] cada evento do sistema é impresso na hora, para acompanhar o cenário.
        monitoramento().definirOuvinte(
            [](const Evento& evento) { painel::imprimirLinha("     " + painel::formatarEvento(evento)); });
    }
    iniciar();   // [SO: THREAD] sobe as threads do núcleo
}

bool SistemaDeTeste::esperarConcluidos(size_t quantidade) const {
    return esperarAte([&] { return foto().spooler.concluidos.size() == quantidade; });
}

bool SistemaDeTeste::esperarImpressao(int idImpressora) const {
    return esperarAte([&] {
        const auto impressora = acharImpressora(foto(), idImpressora);
        // "impressora &&" = achou? ; "trabalho.has_value()" = está com algum trabalho agora?
        return impressora && impressora->trabalho.has_value();
    });
}

// Mede quanto tempo (em ms reais) o encerramento seguro leva. Os cenários usam isso para provar que
// o encerramento não fica preso esperando um trabalho longo terminar.
double SistemaDeTeste::medirEncerramento() {
    const auto inicio = std::chrono::steady_clock::now();
    encerrar();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
}

// Configuração padrão dos testes: limites pequenos para as situações acontecerem rápido.
// "msPorSegundoSimulado" acelera o relógio (ex.: 20 = cada segundo simulado dura 20 ms reais).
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

// criarLote("A", 3, 5) -> A_1.pdf, A_2.pdf, A_3.pdf, cada um com 5 páginas.
std::vector<PedidoDeImpressao> criarLote(const std::string& nome, int quantidade, int paginas) {
    std::vector<PedidoDeImpressao> pedidos;
    for (int i = 1; i <= quantidade; i++) pedidos.push_back({nome + "_" + std::to_string(i) + ".pdf", paginas});
    return pedidos;
}

// Espera até a condição ficar verdadeira (true) ou até estourar o limite de 20 s (false).
bool esperarAte(const std::function<bool()>& condicao) {
    const auto limite = std::chrono::steady_clock::now() + LIMITE_DE_ESPERA;
    while (!condicao()) {
        if (std::chrono::steady_clock::now() > limite) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));   // ≈ Thread.sleep(5)
    }
    return true;
}

// [SO: THREAD] Cria "quantidade" threads, cada uma rodando tarefa(i), TODAS AO MESMO TEMPO.
// [SO: JOIN] std::jthread faz join automaticamente quando é destruído. Quando esta função termina, o
// vetor "threads" é destruído e espera todas as threads acabarem (RAII). Não precisa chamar join().
void emParalelo(int quantidade, const std::function<void(int)>& tarefa) {
    std::vector<std::jthread> threads;
    for (int i = 0; i < quantidade; i++) threads.emplace_back(tarefa, i);
}

// Compara números com tolerância (tempos medidos nunca são exatos).
bool proximo(double medido, double esperado, double tolerancia) {
    return std::fabs(medido - esperado) <= tolerancia;
}

// Desenha a tabela num texto em memória e imprime de uma vez (as linhas não se misturam com as de
// outras threads).
void imprimirTabela(const std::vector<TrabalhoImpressao>& trabalhos, const ResumoDeTempos& resumo) {
    std::ostringstream tabela;   // ≈ StringBuilder
    painel::desenharTabelaDeTempos(tabela, trabalhos, resumo);
    painel::imprimirLinha(tabela.str());
}

std::optional<FotoImpressora> acharImpressora(const FotoSistema& foto, int id) {
    for (const FotoWorker& worker : foto.workers) {
        const auto impressora = achar(worker.impressoras, [&](const FotoImpressora& i) { return i.id == id; });
        if (impressora) return impressora;
    }
    return std::nullopt;
}

std::optional<FotoWorker> acharWorker(const FotoSistema& foto, int id) {
    return achar(foto.workers, [&](const FotoWorker& w) { return w.id == id; });
}

std::optional<FotoProcesso> acharProcesso(const FotoSistema& foto, const std::string& nome) {
    return achar(foto.processos, [&](const FotoProcesso& p) { return p.nome == nome; });
}

std::optional<TrabalhoImpressao> acharTrabalho(const std::vector<TrabalhoImpressao>& lista,
                                               const std::string& arquivo) {
    return achar(lista, [&](const TrabalhoImpressao& t) { return t.nomeArquivo == arquivo; });
}
}
