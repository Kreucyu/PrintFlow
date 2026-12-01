#include "interface/InterfaceTerminal.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <iostream>
#include <sstream>
#include <thread>

#include "interface/Demonstracao.hpp"
#include "interface/LeituraDeNumeros.hpp"
#include "interface/Painel.hpp"
#include "monitoramento/Metricas.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"
#include "testes/Cenarios.hpp"

using painel::cor;
namespace cores = painel::cores;

namespace {

bool logAoVivoLigado = false;

std::vector<std::string> separar(const std::string& linha) {
    std::istringstream entrada(linha);
    std::vector<std::string> partes;
    std::string parte;
    while (entrada >> parte) partes.push_back(parte);
    return partes;
}

std::string minusculas(std::string texto) {
    std::transform(texto.begin(), texto.end(), texto.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return texto;
}

// Aceita "5", "J5" ou "#5".
bool lerInteiro(const std::string& texto, int& valor) {
    std::string limpo = texto;
    if (!limpo.empty() && (limpo[0] == 'J' || limpo[0] == 'j' || limpo[0] == '#')) limpo = limpo.substr(1);
    return lerInteiroEstrito(limpo, valor);
}

// Aceita "1.5" e "1,5" (mas não "nan", "inf" ou "1.5abc").
bool lerDecimal(const std::string& texto, double& valor) {
    std::string limpo = texto;
    std::replace(limpo.begin(), limpo.end(), ',', '.');
    return lerRealEstrito(limpo, valor);
}

void erro(const std::string& mensagem) { std::cout << cor(cores::VERMELHO, " ✘ " + mensagem) << '\n'; }
void sucesso(const std::string& mensagem) { std::cout << cor(cores::VERDE, " ✔ ") << mensagem << '\n'; }
void dica(const std::string& mensagem) { std::cout << cor(cores::CINZA, "   " + mensagem) << '\n'; }

}  // namespace

InterfaceTerminal::InterfaceTerminal(const Configuracao& config) : sistema(config) {}

// =============================================================================
// Laço principal
// =============================================================================
bool InterfaceTerminal::executar() {
    std::string motivo;
    if (!sistema.iniciar(&motivo)) {
        std::cerr << "não foi possível iniciar: " << motivo << '\n';
        return false;
    }
    sistema.adicionarWorker("worker-1");
    mostrarBoasVindas();

    std::string linha;
    while (true) {
        std::cout << cor(cores::AZUL, "printflow> ") << std::flush;
        if (!std::getline(std::cin, linha)) break;  // fim da entrada (Ctrl+Z / Ctrl+D)
        std::vector<std::string> partes = separar(linha);
        if (partes.empty()) continue;
        try {
            if (!executarComando(partes)) break;
        } catch (const std::exception& e) {
            erro(std::string("erro inesperado: ") + e.what());
        }
    }

    std::cout << "\n Encerrando o PrintFlow com segurança (acordando e aguardando todas as threads)...\n";
    ligarLogAoVivo(false);
    sistema.encerrar();
    FotoSistema foto = sistema.foto(0);
    painel::titulo(std::cout, "RELATÓRIO FINAL");
    if (foto.spooler.concluidos.empty()) {
        dica("(nenhum trabalho concluído)");
    } else {
        painel::desenharTabelaDeTempos(std::cout, foto.spooler.concluidos, calcularResumo(foto.spooler.concluidos));
    }
    std::cout << "   Preservados na fila: " << foto.spooler.fila.size() << "   Na DLQ: " << foto.spooler.dlq.size()
              << "   Páginas impressas: " << foto.paginasImpressas << "\n\n Até a próxima!\n";
    return true;
}

bool InterfaceTerminal::executarComando(const std::vector<std::string>& partes) {
    const std::string comando = minusculas(partes[0]);
    const size_t argumentos = partes.size() - 1;

    // ----- Sistema --------------------------------------------------------------
    if (comando == "sair" || comando == "exit" || comando == "quit") return false;
    if (comando == "ajuda" || comando == "help" || comando == "?") { mostrarAjuda(); return true; }
    if (comando == "limpar" || comando == "cls" || comando == "clear") { painel::limparTela(std::cout); return true; }
    if (comando == "config") { mostrarConfiguracao(); return true; }

    if (comando == "log") {
        if (argumentos < 1 || (minusculas(partes[1]) != "on" && minusculas(partes[1]) != "off")) {
            erro("uso: log on|off");
        } else {
            ligarLogAoVivo(minusculas(partes[1]) == "on");
            sucesso(std::string("log ao vivo ") + (logAoVivoLigado ? "LIGADO" : "DESLIGADO"));
        }
        return true;
    }
    if (comando == "monitoramento") {
        if (argumentos < 1 || (minusculas(partes[1]) != "on" && minusculas(partes[1]) != "off")) {
            erro("uso: monitoramento on|off");
        } else {
            bool ligar = minusculas(partes[1]) == "on";
            sistema.monitoramento().definirAtivo(ligar);
            sucesso(std::string("monitoramento ") + (ligar ? "LIGADO" : "DESLIGADO"));
            if (!ligar) dica("o sistema continua imprimindo normalmente: o monitoramento só OBSERVA");
        }
        return true;
    }

    // ----- Visualização -----------------------------------------------------------
    if (comando == "painel") {
        FotoSistema foto = sistema.foto(10);
        painel::desenharPainel(std::cout, foto, calcularMetricas(foto));
        return true;
    }
    if (comando == "monitor") {
        double segundos = 15.0;
        if (argumentos >= 1 && !lerDecimal(partes[1], segundos)) {
            erro("uso: monitor [segundos]");
            return true;
        }
        const std::string invalido = validarReal("segundos", segundos, 0.0, limites::MONITOR_MAXIMO);
        if (!invalido.empty()) {
            erro(invalido);
            return true;
        }
        monitorarAoVivo(segundos);
        return true;
    }
    if (comando == "fila") { FotoSistema f = sistema.foto(0); painel::desenharFila(std::cout, f, 1000); return true; }
    if (comando == "impressoras" || comando == "workers") {
        FotoSistema f = sistema.foto(0);
        painel::desenharWorkersEImpressoras(std::cout, f);
        return true;
    }
    if (comando == "processos") { FotoSistema f = sistema.foto(0); painel::desenharProcessos(std::cout, f); return true; }
    if (comando == "dlq") { FotoSistema f = sistema.foto(0); painel::desenharDLQ(std::cout, f); return true; }
    if (comando == "eventos") {
        int quantidade = 20;
        if (argumentos >= 1 && !lerInteiro(partes[1], quantidade)) quantidade = 20;
        FotoSistema f = sistema.foto(static_cast<size_t>(std::max(1, quantidade)));
        painel::titulo(std::cout, "EVENTOS (mais antigo primeiro)");
        painel::desenharEventos(std::cout, f.eventos, false);
        return true;
    }
    if (comando == "metricas" || comando == "métricas") {
        FotoSistema f = sistema.foto(0);
        painel::desenharMetricas(std::cout, calcularMetricas(f), f);
        return true;
    }
    if (comando == "relatorio" || comando == "relatório") {
        FotoSistema f = sistema.foto(0);
        painel::titulo(std::cout, "RELATÓRIO DE TEMPOS (trabalhos concluídos, segundos simulados)");
        if (f.spooler.concluidos.empty()) dica("(nenhum trabalho concluído ainda)");
        else painel::desenharTabelaDeTempos(std::cout, f.spooler.concluidos, calcularResumo(f.spooler.concluidos));
        return true;
    }
    if (comando == "prometheus") {
        if (argumentos >= 1) {
            std::string motivo;
            if (sistema.exportarPrometheus(partes[1], &motivo)) sucesso("métricas gravadas em '" + partes[1] + "'");
            else erro("não foi possível gravar '" + partes[1] + "': " + motivo);
        } else {
            std::cout << sistema.textoPrometheus();
        }
        return true;
    }

    // ----- Processos e trabalhos -----------------------------------------------------
    if (comando == "imprimir") { comandoImprimir(partes); return true; }
    if (comando == "processo") { comandoProcesso(partes); return true; }
    if (comando == "carga") { comandoCarga(partes); return true; }

    // ----- Impressoras -----------------------------------------------------------------
    if (comando == "add-impressora") {
        double velocidade = 0.0;
        int idWorker = 0;
        if (argumentos < 2 || !lerDecimal(partes[2], velocidade) ||
            (argumentos >= 3 && !lerInteiro(partes[3], idWorker))) {
            erro("uso: add-impressora <nome> <páginas por segundo> [idWorker]");
            return true;
        }
        std::string invalido = validarVelocidade(velocidade);
        if (invalido.empty()) invalido = validarTexto("nome da impressora", partes[1]);
        if (!invalido.empty()) {
            erro(invalido);
            return true;
        }
        int id = sistema.adicionarImpressora(partes[1], velocidade, idWorker);
        if (id > 0) sucesso("impressora #" + std::to_string(id) + " '" + partes[1] + "' adicionada (DISPONIVEL)");
        else erro("não foi possível adicionar (worker inexistente?)");
        return true;
    }
    if (comando == "rm-impressora") {
        int id = 0;
        if (argumentos < 1 || !lerInteiro(partes[1], id)) {
            erro("uso: rm-impressora <id> [graciosa]");
            return true;
        }
        bool graciosa = argumentos >= 2 && minusculas(partes[2]) == "graciosa";
        if (graciosa) dica("remoção graciosa: aguardando a impressora terminar o trabalho atual...");
        if (sistema.removerImpressora(id, graciosa)) sucesso("impressora #" + std::to_string(id) + " removida");
        else erro("impressora #" + std::to_string(id) + " não encontrada");
        return true;
    }
    if (comando == "falhar-impressora" || comando == "reparar-impressora") {
        int id = 0;
        if (argumentos < 1 || !lerInteiro(partes[1], id)) {
            erro("uso: " + comando + " <id>");
            return true;
        }
        bool feito = comando == "falhar-impressora" ? sistema.falharImpressora(id) : sistema.repararImpressora(id);
        if (feito) sucesso(comando == "falhar-impressora" ? "falha simulada na impressora #" + std::to_string(id)
                                                          : "impressora #" + std::to_string(id) + " reparada");
        else erro("não foi possível (id inexistente ou estado incompatível)");
        return true;
    }

    // ----- Workers --------------------------------------------------------------------------
    if (comando == "add-worker") {
        int id = sistema.adicionarWorker(argumentos >= 1 ? partes[1] : "");
        if (id > 0) sucesso("worker #" + std::to_string(id) + " adicionado (ONLINE)");
        else erro("não foi possível adicionar o worker");
        return true;
    }
    if (comando == "rm-worker" || comando == "falhar-worker" || comando == "recuperar-worker") {
        int id = 0;
        if (argumentos < 1 || !lerInteiro(partes[1], id)) {
            erro("uso: " + comando + " <idWorker>");
            return true;
        }
        bool feito = false;
        if (comando == "rm-worker") feito = sistema.removerWorker(id);
        else if (comando == "falhar-worker") feito = sistema.simularFalhaDoWorker(id);
        else feito = sistema.recuperarWorker(id);
        if (!feito) {
            erro("não foi possível (id inexistente ou estado incompatível)");
        } else if (comando == "falhar-worker") {
            sucesso("worker #" + std::to_string(id) + " parou de responder");
            dica("acompanhe com 'monitor': ONLINE -> DEGRADED -> OFFLINE conforme o heartbeat atrasa");
        } else if (comando == "recuperar-worker") {
            sucesso("worker #" + std::to_string(id) + " voltou a responder");
            dica("acompanhe com 'monitor': OFFLINE -> RECOVERING -> ONLINE");
        } else {
            sucesso("worker #" + std::to_string(id) + " removido");
        }
        return true;
    }

    // ----- DLQ ----------------------------------------------------------------------------------
    if (comando == "reenviar") {
        int id = 0;
        if (argumentos < 1 || !lerInteiro(partes[1], id)) {
            erro("uso: reenviar <idTrabalho>   (ex.: reenviar 7 ou reenviar J7)");
            return true;
        }
        std::string motivo;
        if (sistema.reenviarDaDLQ(id, motivo)) sucesso(nomeDoTrabalho(id) + " voltou para a fila");
        else erro(motivo);
        return true;
    }

    // ----- Testes e demonstração ------------------------------------------------------------------
    if (comando == "demo") { montarDemonstracao(); return true; }
    if (comando == "cenarios" || comando == "cenários") { cenarios::listar(std::cout); return true; }
    if (comando == "cenario" || comando == "cenário") {
        int numero = 0;
        if (argumentos < 1 || !lerInteiro(partes[1], numero)) {
            erro("uso: cenario <número>   (veja a lista com 'cenarios')");
            return true;
        }
        cenarios::executar(numero);
        return true;
    }
    if (comando == "testes") { cenarios::executarTodos(); return true; }

    erro("comando desconhecido: '" + partes[0] + "'. Digite 'ajuda'.");
    return true;
}

// =============================================================================
// Comandos com mais de uma etapa
// =============================================================================
void InterfaceTerminal::comandoImprimir(const std::vector<std::string>& partes) {
    int paginas = 0;
    if (partes.size() < 3 || !lerInteiro(partes[2], paginas)) {
        erro("uso: imprimir <arquivo> <páginas> [nomeDoProcesso]");
        return;
    }
    std::string nome = partes.size() >= 4 ? partes[3] : "";
    std::string motivo;
    int id = sistema.criarProcesso(nome, {{partes[1], paginas}}, &motivo);
    if (id > 0) sucesso("processo #" + std::to_string(id) + " criado; ele entrega '" + partes[1] + "' ao spool e termina");
    else erro(motivo);
}

void InterfaceTerminal::comandoProcesso(const std::vector<std::string>& partes) {
    if (partes.size() < 3) {
        erro("uso: processo <nome> <arquivo:páginas[:intervalo]> [arquivo:páginas ...]");
        dica("exemplo: processo Financeiro relatorio.pdf:30 notas.txt:3:2   (envia notas.txt 2 s depois)");
        return;
    }
    std::vector<PedidoDeImpressao> pedidos;
    for (size_t i = 2; i < partes.size(); i++) {
        std::vector<std::string> campos;
        std::stringstream fluxo(partes[i]);
        std::string campo;
        while (std::getline(fluxo, campo, ':')) campos.push_back(campo);
        PedidoDeImpressao pedido;
        if (campos.size() < 2 || campos.size() > 3 || campos[0].empty() || !lerInteiro(campos[1], pedido.paginas) ||
            (campos.size() == 3 && !lerDecimal(campos[2], pedido.intervaloAntes))) {
            erro("pedido inválido: '" + partes[i] + "' (use arquivo:páginas ou arquivo:páginas:intervalo)");
            return;
        }
        pedido.arquivo = campos[0];
        const std::string invalido = validarPedido(pedido);
        if (!invalido.empty()) {
            erro("pedido inválido: '" + partes[i] + "' (" + invalido + ")");
            return;
        }
        pedidos.push_back(pedido);
    }
    size_t quantidade = pedidos.size();
    std::string motivo;
    int id = sistema.criarProcesso(partes[1], std::move(pedidos), &motivo);
    if (id > 0) sucesso("processo #" + std::to_string(id) + " '" + partes[1] + "' criado com " + std::to_string(quantidade) + " pedido(s)");
    else erro(motivo);
}

void InterfaceTerminal::comandoCarga(const std::vector<std::string>& partes) {
    int processos = 0;
    int trabalhos = 0;
    int maximoDePaginas = 10;
    if (partes.size() < 3 || !lerInteiro(partes[1], processos) || !lerInteiro(partes[2], trabalhos) ||
        (partes.size() >= 4 && !lerInteiro(partes[3], maximoDePaginas))) {
        erro("uso: carga <processos> <trabalhos por processo> [máximo de páginas]");
        return;
    }
    const std::string invalido = validarCarga(processos, trabalhos, maximoDePaginas);  // mesmos limites da GUI
    if (!invalido.empty()) {
        erro(invalido);
        return;
    }
    std::uniform_int_distribution<int> sorteioDePaginas(1, maximoDePaginas);
    std::uniform_real_distribution<double> sorteioDeIntervalo(0.0, 2.0);
    for (int p = 0; p < processos; p++) {
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= trabalhos; k++) {
            pedidos.push_back({"carga_" + std::to_string(k) + ".pdf", sorteioDePaginas(gerador), sorteioDeIntervalo(gerador)});
        }
        sistema.criarProcesso("", std::move(pedidos));
    }
    sucesso(std::to_string(processos) + " processos criados, " + std::to_string(processos * trabalhos) +
            " trabalhos no total (1 a " + std::to_string(maximoDePaginas) + " páginas cada)");
    dica("acompanhe com 'monitor'");
}

void InterfaceTerminal::montarDemonstracao() {
    int segundoWorker = ::montarDemonstracao(sistema);  // mesma demo da GUI
    sucesso("demonstração montada: 2 workers, 3 impressoras (4, 2 e 1 pág/s) e 3 processos");
    dica("experimente: monitor 20  ·  impressoras  ·  rm-impressora 1  ·  falhar-worker " +
         std::to_string(segundoWorker) + "  ·  relatorio");
}

// =============================================================================
// Telas
// =============================================================================
void InterfaceTerminal::monitorarAoVivo(double segundos) {
    bool logEstavaLigado = logAoVivoLigado;
    ligarLogAoVivo(false);  // o log ao vivo bagunçaria a tela
    auto fim = std::chrono::steady_clock::now() + std::chrono::duration<double>(segundos);
    while (std::chrono::steady_clock::now() < fim) {
        std::ostringstream quadro;
        painel::limparTela(quadro);
        FotoSistema foto = sistema.foto(10);
        painel::desenharPainel(quadro, foto, calcularMetricas(foto));
        double restante = std::chrono::duration<double>(fim - std::chrono::steady_clock::now()).count();
        quadro << cor(cores::CINZA, "\n monitor ao vivo · atualiza a cada 0,5 s · termina em " +
                                        decimal(std::max(0.0, restante), 0) + " s")
               << '\n';
        std::cout << quadro.str() << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (logEstavaLigado) ligarLogAoVivo(true);
}

void InterfaceTerminal::ligarLogAoVivo(bool ligar) {
    logAoVivoLigado = ligar;
    if (ligar) {
        sistema.monitoramento().definirOuvinte(
            [](const Evento& evento) { painel::imprimirLinha(" " + painel::formatarEvento(evento)); });
    } else {
        sistema.monitoramento().definirOuvinte(nullptr);
    }
}

void InterfaceTerminal::mostrarBoasVindas() {
    std::cout << cor(cores::AZUL, R"BANNER(
   ____       _       _   _____ _
  |  _ \ _ __(_)_ __ | |_|  ___| | _____      __
  | |_) | '__| | '_ \| __| |_  | |/ _ \ \ /\ / /
  |  __/| |  | | | | | |_|  _| | | (_) \ V  V /
  |_|   |_|  |_|_| |_|\__|_|   |_|\___/ \_/\_/
)BANNER") << '\n';
    std::cout << cor(cores::NEGRITO, "  Simulador de Spooling de Impressão") << cor(cores::CINZA, "  ·  Sistemas Operacionais") << "\n\n";
    const Configuracao& c = sistema.configuracao();
    dica("relógio: 1 s simulado = " + decimal(c.msReaisPorSegundoSimulado, 0) + " ms reais · política " +
         nomeDaPolitica(c.politica) + " · capacidade do spool " + std::to_string(c.capacidadeDoSpool));
    dica("o worker-1 já existe (sem impressoras).");
    std::cout << '\n';
    dica("Comece por:  demo   e depois   monitor 20      (ou 'ajuda' para todos os comandos)");
    std::cout << '\n';
}

void InterfaceTerminal::mostrarAjuda() {
    auto linha = [](const std::string& comando, const std::string& descricao) {
        std::cout << "   " << painel::ajustar(comando, 44) << cor(cores::CINZA, descricao) << '\n';
    };
    auto secao = [](const std::string& nome) { std::cout << '\n' << cor(cores::NEGRITO, " " + nome) << '\n'; };

    secao("VISUALIZAÇÃO");
    linha("painel", "estado geral do sistema");
    linha("monitor [segundos]", "painel ao vivo (padrão: 15 s)");
    linha("fila | impressoras | workers | processos | dlq", "listas detalhadas");
    linha("eventos [n]", "últimos n eventos do log (padrão: 20)");
    linha("metricas", "todas as métricas");
    linha("relatorio", "espera/retorno de cada trabalho + médias");
    linha("prometheus [arquivo]", "métricas no formato Prometheus");
    secao("PROCESSOS E TRABALHOS");
    linha("imprimir <arquivo> <páginas> [processo]", "um processo envia um trabalho");
    linha("processo <nome> <arq:pág[:intervalo]> ...", "um processo envia vários trabalhos");
    linha("carga <processos> <trabalhos> [maxPág]", "vários processos ao mesmo tempo");
    secao("IMPRESSORAS");
    linha("add-impressora <nome> <pág/s> [idWorker]", "entra DISPONIVEL e já pega trabalho");
    linha("rm-impressora <id> [graciosa]", "imediata (padrão) ou graciosa");
    linha("falhar-impressora <id>", "simula atolamento (interrupção)");
    linha("reparar-impressora <id>", "COM_FALHA -> DISPONIVEL");
    secao("WORKERS");
    linha("add-worker [nome]", "novo nó de trabalho (ONLINE)");
    linha("rm-worker <id>", "remove o worker e suas impressoras");
    linha("falhar-worker <id>", "o worker para de mandar heartbeat");
    linha("recuperar-worker <id>", "o worker volta a responder");
    secao("RECUPERAÇÃO");
    linha("reenviar <idTrabalho>", "tira um trabalho da DLQ e devolve à fila");
    secao("TESTES E DEMONSTRAÇÃO");
    linha("demo", "monta um cenário pronto para apresentar");
    linha("cenarios", "lista os cenários de teste");
    linha("cenario <n>", "executa um cenário (em um sistema separado)");
    linha("testes", "executa todos os cenários");
    secao("SISTEMA");
    linha("log on|off", "mostra cada evento assim que acontece");
    linha("monitoramento on|off", "liga/desliga o monitoramento (a impressão continua)");
    linha("config", "mostra a configuração");
    linha("limpar | ajuda | sair", "");
    std::cout << '\n';
}

void InterfaceTerminal::mostrarConfiguracao() {
    const Configuracao& c = sistema.configuracao();
    painel::titulo(std::cout, "CONFIGURAÇÃO (definida ao iniciar; veja 'printflow --ajuda')");
    auto item = [](const std::string& nome, const std::string& valor) {
        std::cout << "   " << painel::ajustar(nome, 40) << valor << '\n';
    };
    item("Relógio (ms reais por segundo simulado)", decimal(c.msReaisPorSegundoSimulado, 0));
    item("Política de escalonamento", nomeDaPolitica(c.politica));
    item("Capacidade do spool", std::to_string(c.capacidadeDoSpool));
    item("Espera máxima por vaga", c.esperaMaximaPorVaga > 0 ? segundos(c.esperaMaximaPorVaga) : "0 (rejeita na hora)");
    item("Limite de falhas (DLQ)", c.limiteDeFalhas > 0 ? std::to_string(c.limiteDeFalhas) : "sem limite");
    item("Intervalo de heartbeat", segundos(c.intervaloHeartbeat));
    item("Atraso para DEGRADED", segundos(c.limiteDegradado));
    item("Timeout para OFFLINE", segundos(c.timeoutOffline));
    item("Heartbeats para recuperar", std::to_string(c.heartbeatsParaRecuperar));
    auto comFalhas = [](const std::string& texto, long long falhas) {
        return falhas > 0 ? texto + "  (" + std::to_string(falhas) + " falha(s) de gravação)" : texto;
    };
    item("Arquivo de log", c.arquivoDeLog.empty()
                               ? "(desligado)"
                               : comFalhas(c.arquivoDeLog, sistema.monitoramento().falhasDeGravacaoNoLog()));
    item("Exportação Prometheus", c.arquivoPrometheus.empty()
                                      ? "(desligada)"
                                      : comFalhas(c.arquivoPrometheus, sistema.falhasDeExportacao()));
    item("Monitoramento", sistema.monitoramento().estaAtivo() ? "ligado" : "DESLIGADO");
}
