// =====================================================================================================
// ARQUIVO: PrintFlow.cpp
//
// Destaque para a apresentação: a ORDEM DO ENCERRAMENTO (método encerrar), que garante que nenhuma
// thread fica presa e nenhum trabalho se perde:
//   1. processos: param de enviar; o spool faz o "corte"; join de cada processo   (produtores primeiro)
//   2. verificador de saúde: para e faz join
//   3. impressoras: interrompem o trabalho (ele volta para a fila) e fazem join
//   4. escalonador: acorda, vê o encerramento e termina; join                      (consumidor depois)
//   5. exportação de métricas: última exportação e join
// =====================================================================================================
#include "nucleo/PrintFlow.hpp"

#include <chrono>
#include <filesystem>    // std::filesystem ≈ java.nio.file.Files / System.IO.File
#include <fstream>       // std::ofstream ≈ FileWriter / StreamWriter
#include <stdexcept>     // exceções padrão (invalid_argument, runtime_error)
#include <system_error>
#include <utility>

#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"

namespace {
// Valida a configuração; se estiver errada, lança exceção. Usada na lista de inicialização do construtor,
// para que NENHUMA peça (nem a thread de ninguém) seja criada com uma configuração inválida.
const Configuracao& exigirValida(const Configuracao& configuracao) {
    const std::string erro = validarConfiguracao(configuracao);
    // [C++] "throw std::invalid_argument(...)" ≈ "throw new IllegalArgumentException(...)" (Java) /
    //       "throw new ArgumentException(...)" (C#). Não há "new": a exceção é um objeto por valor.
    if (!erro.empty()) throw std::invalid_argument("configuração inválida: " + erro);
    return configuracao;
}
}

// Construtor: monta as peças NA ORDEM dos campos do .hpp. Nenhuma thread é criada aqui (só em iniciar()).
PrintFlow::PrintFlow(const Configuracao& configuracao)
    : config(exigirValida(configuracao)),
      relogioSimulado(config.msReaisPorSegundoSimulado),
      monitor(relogioSimulado, config.maximoDeEventosGuardados, config.monitoramentoAtivo),
      spooler(config, relogioSimulado, monitor),
      gerenciador(relogioSimulado, spooler, monitor),
      escalonador(spooler, gerenciador, monitor, config.politica),
      verificador(config, relogioSimulado, gerenciador) {}

// Destrutor: encerra tudo. Depois disso os campos são destruídos (na ordem inversa da construção).
PrintFlow::~PrintFlow() {
    encerrar();
}

// -----------------------------------------------------------------------------------------------------
// iniciar: liga o sistema.
// -----------------------------------------------------------------------------------------------------
void PrintFlow::iniciar() {
    // [SO: MUTEX] Segura a trava do ciclo de vida durante o método inteiro.
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (iniciado || encerrado) return;   // não inicia duas vezes nem depois de encerrado

    // Se algum arquivo pedido não puder ser aberto/gravado, lança exceção ANTES de criar qualquer thread.
    if (!config.arquivoDeLog.empty() && !monitor.abrirArquivoDeLog(config.arquivoDeLog)) {
        throw std::runtime_error("não foi possível abrir o arquivo de log '" + config.arquivoDeLog + "'");
    }
    if (!config.arquivoPrometheus.empty() && !exportarPrometheus(config.arquivoPrometheus)) {
        throw std::runtime_error("não foi possível exportar as métricas para '" + config.arquivoPrometheus + "'");
    }

    iniciado = true;
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "iniciado | relógio: 1 s simulado = " + decimal(config.msReaisPorSegundoSimulado, 0) +
                          " ms reais | política " + nomeDaPolitica(config.politica) +
                          " | capacidade do spool " + std::to_string(config.capacidadeDoSpool));
    // [SO: THREAD] Cria as threads permanentes do sistema.
    escalonador.iniciar();
    verificador.iniciar();
    if (!config.arquivoPrometheus.empty()) {
        threadExportacao = std::thread(&PrintFlow::executarExportacao, this);
    }
}

// -----------------------------------------------------------------------------------------------------
// encerrar: desliga o sistema numa ordem segura (ver o topo do arquivo). Pode ser chamado mais de uma vez.
// -----------------------------------------------------------------------------------------------------
void PrintFlow::encerrar() {
    // [SO: DEADLOCK] Segurar esta trava durante os joins é seguro porque NENHUMA thread interna usa esta
    // trava: as threads que estamos esperando nunca vão ficar presas esperando por ela.
    std::lock_guard<std::mutex> trava(mutexCicloDeVida);
    if (encerrado) return;
    encerrado = true;

    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow", "encerrando: processos, escalonador e impressoras");
    encerrarProcessos();              // 1. produtores param; corte no spool; join dos processos
    verificador.encerrar();           // 2. verificador de saúde: join
    gerenciador.encerrar();           // 3. impressoras: interrompem, devolvem o trabalho à fila; join
    escalonador.aguardarTermino();    // 4. escalonador (já acordado pelo corte do spool): join
    encerrarExportacao();             // 5. exportação: join

    // Resumo final: o que terminou, o que ficou preservado na fila (não se perde) e o que está na DLQ.
    const FotoSpooler resultado = spooler.foto();
    monitor.registrar(TipoEvento::SISTEMA, "PrintFlow",
                      "encerrado: todas as threads terminaram | " + std::to_string(resultado.concluidos.size()) +
                          " concluído(s), " + std::to_string(resultado.fila.size()) +
                          " preservado(s) na fila, " + std::to_string(resultado.dlq.size()) + " na DLQ");
}

// Passo 1 do encerramento: os PRODUTORES.
void PrintFlow::encerrarProcessos() {
    std::lock_guard<std::mutex> trava(mutexProcessos);
    aceitandoProcessos = false;                                   // nenhum processo novo
    for (const auto& processo : processos) processo->cancelar();  // acorda quem espera o intervalo
    // Corte no spool: nada entra depois disso; quem espera vaga desiste em até 50 ms; o escalonador acorda.
    spooler.encerrar();
    // [SO: JOIN] espera cada thread de processo terminar.
    for (const auto& processo : processos) processo->aguardarTermino();
}

// -----------------------------------------------------------------------------------------------------
// criarProcesso: valida, cria o objeto Processo e inicia a thread dele.
// -----------------------------------------------------------------------------------------------------
int PrintFlow::criarProcesso(const std::string& nome, std::vector<PedidoDeImpressao> pedidos) {
    if (!validarProcesso(nome, pedidos).empty()) return 0;

    std::lock_guard<std::mutex> trava(mutexProcessos);
    if (!aceitandoProcessos) return 0;

    const int id = static_cast<int>(processos.size()) + 1;
    const std::string nomeFinal = nome.empty() ? "P" + std::to_string(id) : nome;
    // [C++] std::make_unique<Processo>(...) ≈ "new Processo(...)", guardado num unique_ptr (dono único).
    processos.push_back(std::make_unique<Processo>(id, nomeFinal, std::move(pedidos), spooler,
                                                   relogioSimulado, monitor));
    // [SO: THREAD] Inicia a thread do processo (ele começa a produzir trabalhos).
    processos.back()->iniciar();
    return id;
}

// -----------------------------------------------------------------------------------------------------
// foto: junta as fotos de cada peça. Cada peça trava o PRÓPRIO mutex enquanto copia os seus dados,
// uma de cada vez (nunca duas travas ao mesmo tempo aqui).
// -----------------------------------------------------------------------------------------------------
FotoSistema PrintFlow::foto(size_t quantidadeDeEventos) const {
    FotoSistema foto;
    foto.agora = relogioSimulado.agora();
    foto.msReaisPorSegundo = config.msReaisPorSegundoSimulado;
    foto.politica = config.politica;
    foto.monitoramentoAtivo = monitor.estaAtivo();
    foto.spooler = spooler.foto();
    foto.workers = gerenciador.foto();
    {
        std::lock_guard<std::mutex> trava(mutexProcessos);
        for (const auto& processo : processos) foto.processos.push_back(processo->foto());
    }
    foto.eventos = monitor.eventosRecentes(quantidadeDeEventos);
    foto.contagens = monitor.todasAsContagens();
    foto.paginasImpressas = monitor.totalDePaginasImpressas();
    return foto;
}

// Gera o texto das métricas no formato do Prometheus (a partir de uma foto, sem eventos).
std::string PrintFlow::textoPrometheus() const {
    const FotoSistema atual = foto(0);
    return gerarTextoPrometheus(atual, calcularMetricas(atual));
}

// -----------------------------------------------------------------------------------------------------
// exportarPrometheus: grava as métricas num arquivo de forma ATÔMICA: escreve num arquivo temporário e
// depois renomeia. Quem lê o arquivo (o Prometheus) nunca vê um arquivo pela metade.
// -----------------------------------------------------------------------------------------------------
bool PrintFlow::exportarPrometheus(const std::string& caminho) const {
    // [SO: MUTEX] Só uma gravação por vez (a thread de exportação e um comando manual podem coincidir).
    std::lock_guard<std::mutex> trava(mutexArquivo);
    // [C++] try/catch funciona como em Java/C#. "const std::exception&" pega qualquer exceção padrão.
    try {
        const std::filesystem::path destino(caminho);
        const std::filesystem::path temporario(caminho + ".tmp");
        std::ofstream arquivo(temporario, std::ios::trunc);   // abre (e esvazia) o temporário
        arquivo << textoPrometheus();                          // escreve o texto
        arquivo.close();

        // [C++] Aqui erros vêm num "error_code" (em vez de exceção). "if (arquivo)" = a escrita deu certo.
        std::error_code erro;
        if (arquivo) std::filesystem::rename(temporario, destino, erro);
        const bool exportou = arquivo && !erro;
        if (!exportou) std::filesystem::remove(temporario, erro);   // não deixa lixo para trás
        return exportou;
    } catch (const std::exception&) {
        return false;
    }
}

// -----------------------------------------------------------------------------------------------------
// executarExportacao: corpo da thread de exportação periódica (só existe se arquivoPrometheus foi pedido).
// -----------------------------------------------------------------------------------------------------
void PrintFlow::executarExportacao() {
    const std::chrono::duration<double> intervalo(config.intervaloExportacao);
    std::unique_lock<std::mutex> trava(mutexExportacao);
    bool funcionava = true;
    bool parar = false;
    while (!parar) {
        // [SO: MONITOR] Dorme pelo intervalo OU até pedirem para parar. Mesmo ao parar, ainda faz uma
        // última exportação (para o arquivo ficar com os números finais).
        parar = cvExportacao.wait_for(trava, intervalo, [this] { return pararExportacao; });
        const bool funciona = exportarPrometheus(config.arquivoPrometheus);
        // Registra a falha só quando ela COMEÇA (não repete o mesmo aviso a cada intervalo).
        if (funcionava && !funciona) {
            monitor.registrar(TipoEvento::SISTEMA, "Prometheus",
                              "falha ao exportar as métricas para '" + config.arquivoPrometheus + "'");
        }
        funcionava = funciona;
    }
}

// Passo 5 do encerramento: para a thread de exportação.
void PrintFlow::encerrarExportacao() {
    {
        std::lock_guard<std::mutex> trava(mutexExportacao);
        pararExportacao = true;
    }
    cvExportacao.notify_all();   // [SO: MONITOR] acorda a thread
    if (threadExportacao.joinable()) threadExportacao.join();   // [SO: JOIN]
}
