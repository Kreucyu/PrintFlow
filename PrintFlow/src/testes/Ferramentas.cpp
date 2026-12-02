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
constexpr std::chrono::seconds LIMITE_DE_ESPERA{20};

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

SistemaDeTeste::SistemaDeTeste(const Configuracao& config, bool mostrarEventos) : PrintFlow(config) {
    if (mostrarEventos) {
        monitoramento().definirOuvinte(
            [](const Evento& evento) { painel::imprimirLinha("     " + painel::formatarEvento(evento)); });
    }
    iniciar();
}

bool SistemaDeTeste::esperarConcluidos(size_t quantidade) const {
    return esperarAte([&] { return foto().spooler.concluidos.size() == quantidade; });
}

bool SistemaDeTeste::esperarImpressao(int idImpressora) const {
    return esperarAte([&] {
        const auto impressora = acharImpressora(foto(), idImpressora);
        return impressora && impressora->trabalho.has_value();
    });
}

double SistemaDeTeste::medirEncerramento() {
    const auto inicio = std::chrono::steady_clock::now();
    encerrar();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
}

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

std::vector<PedidoDeImpressao> criarLote(const std::string& nome, int quantidade, int paginas) {
    std::vector<PedidoDeImpressao> pedidos;
    for (int i = 1; i <= quantidade; i++) pedidos.push_back({nome + "_" + std::to_string(i) + ".pdf", paginas});
    return pedidos;
}

bool esperarAte(const std::function<bool()>& condicao) {
    const auto limite = std::chrono::steady_clock::now() + LIMITE_DE_ESPERA;
    while (!condicao()) {
        if (std::chrono::steady_clock::now() > limite) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

void emParalelo(int quantidade, const std::function<void(int)>& tarefa) {
    std::vector<std::jthread> threads;
    for (int i = 0; i < quantidade; i++) threads.emplace_back(tarefa, i);
}

bool proximo(double medido, double esperado, double tolerancia) {
    return std::fabs(medido - esperado) <= tolerancia;
}

void imprimirTabela(const std::vector<TrabalhoImpressao>& trabalhos, const ResumoDeTempos& resumo) {
    std::ostringstream tabela;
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
