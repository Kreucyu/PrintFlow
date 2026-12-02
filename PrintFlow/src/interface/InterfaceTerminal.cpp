// =====================================================================================================
// ARQUIVO: InterfaceTerminal.cpp
//
// Como funciona a CLI:
//   1. criarSecoes() monta uma TABELA de comandos. Cada comando tem uma lambda com a ação.
//   2. executar() inicia o sistema e entra no laço: lê uma linha, chama executarLinha().
//   3. executarLinha() separa as palavras, acha o comando na tabela e chama a lambda dele.
//   4. Erros de digitação viram exceções (std::invalid_argument), que o laço captura e mostra em vermelho.
//   5. "sair" encerra o sistema com segurança (PrintFlow::encerrar faz join de todas as threads).
// =====================================================================================================
#include "interface/InterfaceTerminal.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "interface/Demonstracao.hpp"
#include "interface/LeituraDeNumeros.hpp"
#include "interface/Painel.hpp"
#include "monitoramento/Metricas.hpp"
#include "nucleo/Formatacao.hpp"
#include "nucleo/Validacao.hpp"
#include "testes/Cenarios.hpp"

// [C++] "using painel::cor;" permite escrever só "cor(...)" em vez de "painel::cor(...)".
//       "namespace cores = painel::cores;" cria um apelido curto para o namespace.
using painel::cor;
namespace cores = painel::cores;

namespace {
// Mensagens padronizadas: erro (vermelho), sucesso (verde) e dica (cinza).
void erro(const std::string& mensagem) { std::cout << cor(cores::VERMELHO, " ✘ " + mensagem) << '\n'; }
void sucesso(const std::string& mensagem) { std::cout << cor(cores::VERDE, " ✔ ") << mensagem << '\n'; }
void dica(const std::string& mensagem) { std::cout << cor(cores::CINZA, "   " + mensagem) << '\n'; }

// Se a condição for falsa, lança exceção com a mensagem (o laço principal mostra o erro).
void exigir(bool condicao, const std::string& problema) {
    if (!condicao) throw std::invalid_argument(problema);
}

// Usa a convenção da Validacao.hpp: texto vazio = válido.
void exigirValido(const std::string& problema) { exigir(problema.empty(), problema); }

// Confirma uma operação do núcleo (que devolve true/false) e mostra a mensagem de sucesso.
void confirmar(bool feito, const std::string& mensagem) {
    exigir(feito, "não foi possível (id inexistente ou estado incompatível)");
    sucesso(mensagem);
}

// Converte para minúsculas (para aceitar "SAIR", "Sair", "sair"...).
// [C++] std::transform aplica a lambda em cada caractere (≈ map do Stream/LINQ, escrevendo no lugar).
std::string minusculas(std::string texto) {
    std::transform(texto.begin(), texto.end(), texto.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return texto;
}

// Separa a linha em palavras (≈ linha.split("\\s+")).
// [C++] "entrada >> parte" lê a próxima palavra do texto; o laço para quando não há mais palavras.
std::vector<std::string> separar(const std::string& linha) {
    std::istringstream entrada(linha);
    std::vector<std::string> partes;
    for (std::string parte; entrada >> parte;) partes.push_back(parte);
    return partes;
}

// Lê um inteiro aceitando prefixos "J" (trabalho, ex.: J7) ou "#" (ex.: #3).
int lerInteiro(std::string texto) {
    const std::string original = texto;
    if (texto.starts_with('J') || texto.starts_with('j') || texto.starts_with('#')) texto.erase(0, 1);
    int valor = 0;
    exigir(lerNumero(texto, valor), "'" + original + "' não é um número inteiro");
    return valor;
}

// Lê um número decimal aceitando vírgula ou ponto (ex.: "2,5" ou "2.5").
double lerDecimal(std::string texto) {
    std::replace(texto.begin(), texto.end(), ',', '.');
    double valor = 0.0;
    exigir(lerNumero(texto, valor), "'" + texto + "' não é um número");
    return valor;
}

// "on" -> true, "off" -> false, outra coisa -> erro.
bool lerLigado(const std::string& texto) {
    const std::string opcao = minusculas(texto);
    exigir(opcao == "on" || opcao == "off", "use on ou off");
    return opcao == "on";
}

// Lê um pedido no formato "arquivo:páginas[:intervalo]" (ex.: "tese.pdf:60:2,5").
PedidoDeImpressao lerPedido(const std::string& texto) {
    std::istringstream entrada(texto);
    std::vector<std::string> campos;
    // std::getline(entrada, campo, ':') lê até o próximo ':' (≈ texto.split(":")).
    for (std::string campo; std::getline(entrada, campo, ':');) campos.push_back(campo);

    exigir((campos.size() == 2 || campos.size() == 3) && !campos[0].empty(),
           "pedido inválido: '" + texto + "' (use arquivo:páginas[:intervalo])");
    // [C++] "return {a, b, c};" monta o PedidoDeImpressao campo a campo, na ordem da struct.
    return {campos[0], lerInteiro(campos[1]), campos.size() == 3 ? lerDecimal(campos[2]) : 0.0};
}
}

// Construtor: cria o PrintFlow com a configuração e monta a tabela de comandos.
InterfaceTerminal::InterfaceTerminal(const Configuracao& config) : sistema(config), secoes(criarSecoes()) {}

// -----------------------------------------------------------------------------------------------------
// criarSecoes: a TABELA de comandos. Cada linha é: {nomes}, parâmetros, descrição, mínimo de argumentos,
// e a lambda que executa o comando. [C++] "[this](A a) { ... }" = lambda que usa o objeto atual (this) e
// recebe os argumentos "a". "using A = const Argumentos&" só encurta a escrita.
// -----------------------------------------------------------------------------------------------------
std::vector<InterfaceTerminal::Secao> InterfaceTerminal::criarSecoes() {
    using A = const Argumentos&;
    return {
        {"VISUALIZAÇÃO", {
            {{"painel"}, "", "estado geral do sistema", 0,
             [this](A) { mostrarPainel(std::cout); }},
            {{"monitor"}, "[segundos]", "painel ao vivo (padrão: 15 s)", 0,
             [this](A a) { monitorarAoVivo(a.empty() ? 15.0 : lerDecimal(a[0])); }},
            {{"fila"}, "", "trabalhos prontos, na ordem de chegada", 0,
             [this](A) { painel::desenharFila(std::cout, sistema.foto(0), 1000); }},
            {{"impressoras", "workers"}, "", "impressoras de cada worker", 0,
             [this](A) { painel::desenharWorkersEImpressoras(std::cout, sistema.foto(0)); }},
            {{"processos"}, "", "processos produtores e seus envios", 0,
             [this](A) { painel::desenharProcessos(std::cout, sistema.foto(0)); }},
            {{"dlq"}, "", "trabalhos que falharam vezes demais", 0,
             [this](A) { painel::desenharDLQ(std::cout, sistema.foto(0)); }},
            {{"eventos"}, "[n]", "últimos n eventos do log (padrão: 20)", 0,
             [this](A a) {
                 const int quantidade = a.empty() ? 20 : std::max(1, lerInteiro(a[0]));
                 painel::titulo(std::cout, "EVENTOS (mais antigo primeiro)");
                 painel::desenharEventos(std::cout, sistema.foto(static_cast<size_t>(quantidade)).eventos, false);
             }},
            {{"metricas", "métricas"}, "", "todas as métricas", 0,
             [this](A) {
                 const FotoSistema foto = sistema.foto(0);
                 painel::desenharMetricas(std::cout, calcularMetricas(foto), foto);
             }},
            {{"relatorio", "relatório"}, "", "espera/retorno de cada trabalho + médias", 0,
             [this](A) { mostrarRelatorio(); }},
            {{"prometheus"}, "[arquivo]", "métricas no formato Prometheus", 0,
             [this](A a) { exportarPrometheus(a); }},
        }},
        {"PROCESSOS E TRABALHOS", {
            // Cria um processo (thread produtora) com UM pedido.
            {{"imprimir"}, "<arquivo> <páginas> [processo]", "um processo envia um trabalho", 2,
             [this](A a) { criarProcesso(a.size() > 2 ? a[2] : "", {{a[0], lerInteiro(a[1])}}); }},
            // Cria um processo com VÁRIOS pedidos.
            {{"processo"}, "<nome> <arq:pág[:intervalo]> ...", "um processo envia vários trabalhos", 2,
             [this](A a) {
                 std::vector<PedidoDeImpressao> pedidos;
                 for (size_t i = 1; i < a.size(); i++) pedidos.push_back(lerPedido(a[i]));
                 criarProcesso(a[0], pedidos);
             }},
            // Cria MUITOS processos de uma vez (teste de carga / concorrência).
            {{"carga"}, "<processos> <trabalhos> [maxPág]", "vários processos ao mesmo tempo", 2,
             [this](A a) { criarCarga(a); }},
        }},
        {"IMPRESSORAS", {
            {{"add-impressora"}, "<nome> <pág/s> [idWorker]", "entra DISPONIVEL e já pega trabalho", 2,
             [this](A a) { adicionarImpressora(a); }},
            {{"rm-impressora"}, "<id> [graciosa]", "imediata (padrão) ou graciosa", 1,
             [this](A a) { removerImpressora(a); }},
            {{"falhar-impressora"}, "<id>", "simula atolamento (interrupção)", 1,
             [this](A a) {
                 confirmar(sistema.falharImpressora(lerInteiro(a[0])), "falha simulada na impressora " + a[0]);
             }},
            {{"reparar-impressora"}, "<id>", "COM_FALHA -> DISPONIVEL", 1,
             [this](A a) {
                 confirmar(sistema.repararImpressora(lerInteiro(a[0])), "impressora " + a[0] + " reparada");
             }},
        }},
        {"WORKERS", {
            {{"add-worker"}, "[nome]", "novo nó de trabalho (ONLINE)", 0,
             [this](A a) {
                 const int id = sistema.adicionarWorker(a.empty() ? "" : a[0]);
                 confirmar(id > 0, "worker #" + std::to_string(id) + " adicionado (ONLINE)");
             }},
            {{"rm-worker"}, "<id>", "remove o worker e suas impressoras", 1,
             [this](A a) { confirmar(sistema.removerWorker(lerInteiro(a[0])), "worker " + a[0] + " removido"); }},
            {{"falhar-worker"}, "<id>", "o worker para de mandar heartbeat", 1,
             [this](A a) {
                 confirmar(sistema.simularFalhaDoWorker(lerInteiro(a[0])), "worker " + a[0] + " parou de responder");
                 dica("acompanhe com 'monitor': ONLINE -> DEGRADED -> OFFLINE conforme o heartbeat atrasa");
             }},
            {{"recuperar-worker"}, "<id>", "o worker volta a responder", 1,
             [this](A a) {
                 confirmar(sistema.recuperarWorker(lerInteiro(a[0])), "worker " + a[0] + " voltou a responder");
                 dica("acompanhe com 'monitor': OFFLINE -> RECOVERING -> ONLINE");
             }},
        }},
        {"RECUPERAÇÃO", {
            {{"reenviar"}, "<idTrabalho>", "tira um trabalho da DLQ e devolve à fila", 1,
             [this](A a) { reenviarTrabalho(a); }},
        }},
        {"TESTES E DEMONSTRAÇÃO", {
            {{"demo"}, "", "monta um cenário pronto para apresentar", 0,
             [this](A) { montarDemonstracao(); }},
            // Os cenários rodam num sistema SEPARADO (não mexem no sistema do modo interativo).
            {{"cenarios", "cenários"}, "", "lista os cenários de teste", 0,
             [](A) { cenarios::listar(std::cout); }},
            {{"cenario", "cenário"}, "<n>", "executa um cenário (em um sistema separado)", 1,
             [](A a) { cenarios::executar(lerInteiro(a[0])); }},
            {{"testes"}, "", "executa todos os cenários", 0,
             [](A) { cenarios::executarTodos(); }},
        }},
        {"SISTEMA", {
            {{"log"}, "<on|off>", "mostra cada evento assim que acontece", 1,
             [this](A a) {
                 ligarLogAoVivo(lerLigado(a[0]));
                 sucesso(std::string("log ao vivo ") + (logAoVivo ? "LIGADO" : "DESLIGADO"));
             }},
            {{"monitoramento"}, "<on|off>", "liga/desliga o monitoramento (a impressão continua)", 1,
             [this](A a) {
                 sistema.monitoramento().definirAtivo(lerLigado(a[0]));
                 sucesso(std::string("monitoramento ") + (sistema.monitoramento().estaAtivo() ? "LIGADO" : "DESLIGADO"));
             }},
            {{"config"}, "", "mostra a configuração", 0,
             [this](A) { mostrarConfiguracao(); }},
            {{"limpar", "cls", "clear"}, "", "limpa a tela", 0,
             [](A) { painel::limparTela(std::cout); }},
            {{"ajuda", "help", "?"}, "", "mostra esta lista", 0,
             [this](A) { mostrarAjuda(); }},
            {{"sair", "exit", "quit"}, "", "encerra o PrintFlow com segurança", 0,
             [this](A) { sair = true; }},
        }},
    };
}

// -----------------------------------------------------------------------------------------------------
// executar: o laço principal da CLI (thread principal).
// -----------------------------------------------------------------------------------------------------
void InterfaceTerminal::executar() {
    sistema.iniciar();                    // [SO: THREAD] nascem as threads do escalonador e do verificador
    sistema.adicionarWorker("worker-1");  // começa com um worker (sem impressoras)
    mostrarBoasVindas();

    std::string linha;
    while (!sair) {
        // "std::flush" força o texto do prompt a aparecer antes de esperar a digitação.
        std::cout << cor(cores::AZUL, "printflow> ") << std::flush;
        // Lê uma linha do teclado (≈ Scanner.nextLine / Console.ReadLine). Fim da entrada -> sai.
        if (!std::getline(std::cin, linha)) break;
        try {
            executarLinha(linha);
        } catch (const std::exception& e) {
            erro(e.what());   // [C++] e.what() = a mensagem da exceção (≈ getMessage() / Message)
        }
    }

    // [SO: JOIN] Encerramento seguro: acorda e espera todas as threads (ver PrintFlow::encerrar).
    std::cout << "\n Encerrando o PrintFlow com segurança (acordando e aguardando todas as threads)...\n";
    ligarLogAoVivo(false);
    sistema.encerrar();
    mostrarRelatorioFinal();
}

// Acha o comando pelo nome (primeira palavra) e executa com o resto das palavras.
void InterfaceTerminal::executarLinha(const std::string& linha) {
    Argumentos argumentos = separar(linha);
    if (argumentos.empty()) return;
    const std::string nome = minusculas(argumentos.front());
    argumentos.erase(argumentos.begin());   // tira o nome; sobram só os argumentos

    for (const Secao& secao : secoes) {
        for (const Comando& comando : secao.comandos) {
            // [C++] std::find(...) == end() = "o nome não está na lista de nomes deste comando".
            if (std::find(comando.nomes.begin(), comando.nomes.end(), nome) == comando.nomes.end()) continue;
            exigir(argumentos.size() >= comando.minimoDeArgumentos, "uso: " + comando.uso());
            comando.acao(argumentos);   // chama a lambda do comando
            return;
        }
    }
    erro("comando desconhecido: '" + nome + "'. Digite 'ajuda'.");
}

// Cria um processo (uma thread produtora) depois de validar a entrada.
void InterfaceTerminal::criarProcesso(const std::string& nome, const std::vector<PedidoDeImpressao>& pedidos) {
    exigirValido(validarProcesso(nome, pedidos));
    const int id = sistema.criarProcesso(nome, pedidos);
    confirmar(id > 0, "processo #" + std::to_string(id) + " criado com " + std::to_string(pedidos.size()) + " pedido(s)");
}

// "carga P T [maxPág]": cria P processos com T trabalhos cada, com páginas e intervalos aleatórios.
// Serve para mostrar MUITAS threads produtoras disputando o spool ao mesmo tempo.
void InterfaceTerminal::criarCarga(const Argumentos& argumentos) {
    const int processos = lerInteiro(argumentos[0]);
    const int trabalhos = lerInteiro(argumentos[1]);
    const int maximoDePaginas = argumentos.size() > 2 ? lerInteiro(argumentos[2]) : 10;
    exigirValido(validarCarga(processos, trabalhos, maximoDePaginas));

    // Sorteios: páginas inteiras entre 1 e o máximo; intervalo real entre 0 e 2 s simulados.
    std::uniform_int_distribution<int> paginas(1, maximoDePaginas);
    std::uniform_real_distribution<double> intervalo(0.0, 2.0);
    for (int p = 0; p < processos; p++) {
        std::vector<PedidoDeImpressao> pedidos;
        for (int k = 1; k <= trabalhos; k++) {
            pedidos.push_back({"carga_" + std::to_string(k) + ".pdf", paginas(gerador), intervalo(gerador)});
        }
        sistema.criarProcesso("", pedidos);   // cada processo é uma thread nova
    }
    sucesso(std::to_string(processos) + " processos criados, " + std::to_string(processos * trabalhos) +
            " trabalhos no total (1 a " + std::to_string(maximoDePaginas) + " páginas cada)");
    dica("acompanhe com 'monitor'");
}

void InterfaceTerminal::adicionarImpressora(const Argumentos& argumentos) {
    const std::string& nome = argumentos[0];
    const double velocidade = lerDecimal(argumentos[1]);
    const int idWorker = argumentos.size() > 2 ? lerInteiro(argumentos[2]) : 0;
    exigirValido(primeiroErro({validarVelocidade(velocidade), validarTexto("nome da impressora", nome)}));

    const int id = sistema.adicionarImpressora(nome, velocidade, idWorker);
    confirmar(id > 0, "impressora #" + std::to_string(id) + " '" + nome + "' adicionada (DISPONIVEL)");
}

// Remoção imediata (o trabalho volta para a fila) ou graciosa (espera o trabalho atual terminar).
// Na CLI a remoção graciosa BLOQUEIA o prompt até a impressora terminar (o join é feito nesta thread).
void InterfaceTerminal::removerImpressora(const Argumentos& argumentos) {
    const bool graciosa = argumentos.size() > 1 && minusculas(argumentos[1]) == "graciosa";
    if (graciosa) dica("remoção graciosa: aguardando a impressora terminar o trabalho atual...");
    confirmar(sistema.removerImpressora(lerInteiro(argumentos[0]), graciosa),
              "impressora " + argumentos[0] + " removida");
}

void InterfaceTerminal::reenviarTrabalho(const Argumentos& argumentos) {
    const int id = lerInteiro(argumentos[0]);
    std::string motivo;
    const bool reenviado = sistema.reenviarDaDLQ(id, motivo);   // "motivo" é o parâmetro de saída
    exigir(reenviado, motivo);
    sucesso(nomeDoTrabalho(id) + " voltou para a fila");
}

// Monta o cenário de demonstração (o mesmo do botão "Demo" da GUI).
void InterfaceTerminal::montarDemonstracao() {
    // [C++] "::montarDemonstracao" (com :: na frente) chama a função GLOBAL de mesmo nome
    //       (a de Demonstracao.hpp), e não este método da classe.
    const int segundoWorker = ::montarDemonstracao(sistema);
    sucesso("demonstração montada: 2 workers, 3 impressoras (4, 2 e 1 pág/s) e 3 processos");
    dica("experimente: monitor 20  ·  impressoras  ·  rm-impressora 1  ·  falhar-worker " +
         std::to_string(segundoWorker) + "  ·  relatorio");
}

// Sem argumento: mostra o texto do Prometheus na tela. Com argumento: grava no arquivo.
void InterfaceTerminal::exportarPrometheus(const Argumentos& argumentos) {
    if (argumentos.empty()) {
        std::cout << sistema.textoPrometheus();
        return;
    }
    const std::string& caminho = argumentos[0];
    exigir(sistema.exportarPrometheus(caminho), "não foi possível gravar '" + caminho + "'");
    sucesso("métricas gravadas em '" + caminho + "'");
}

// Log ao vivo: registra um "ouvinte" no Monitoramento, chamado a cada evento (por QUALQUER thread).
// O ouvinte só imprime a linha (painel::imprimirLinha tem o próprio mutex para o terminal).
void InterfaceTerminal::ligarLogAoVivo(bool ligar) {
    logAoVivo = ligar;
    if (ligar) {
        sistema.monitoramento().definirOuvinte(
            [](const Evento& evento) { painel::imprimirLinha(" " + painel::formatarEvento(evento)); });
    } else {
        sistema.monitoramento().definirOuvinte(nullptr);
    }
}

// "monitor N": redesenha o painel a cada 0,5 s durante N segundos (reais).
void InterfaceTerminal::monitorarAoVivo(double segundos) {
    exigirValido(validarReal("segundos", segundos, 0.0, limites::MONITOR_MAXIMO));

    const bool logEstavaLigado = logAoVivo;
    ligarLogAoVivo(false);   // desliga o log ao vivo para não bagunçar o painel
    const auto fim = std::chrono::steady_clock::now() + std::chrono::duration<double>(segundos);
    while (std::chrono::steady_clock::now() < fim) {
        const std::chrono::duration<double> restante = fim - std::chrono::steady_clock::now();
        // Monta o quadro inteiro num texto e escreve de uma vez (evita "piscar" na tela).
        std::ostringstream quadro;
        painel::limparTela(quadro);
        mostrarPainel(quadro);
        quadro << cor(cores::CINZA, "\n monitor ao vivo · atualiza a cada 0,5 s · termina em " +
                                        decimal(restante.count(), 0) + " s")
               << '\n';
        std::cout << quadro.str() << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    ligarLogAoVivo(logEstavaLigado);
}

// Desenha o painel a partir de uma FOTO (cópia) do sistema.
void InterfaceTerminal::mostrarPainel(std::ostream& saida) {
    const FotoSistema foto = sistema.foto(10);
    painel::desenharPainel(saida, foto, calcularMetricas(foto));
}

// Relatório do checkpoint: espera e retorno de cada trabalho concluído + médias.
void InterfaceTerminal::mostrarRelatorio() {
    const std::vector<TrabalhoImpressao> concluidos = sistema.foto(0).spooler.concluidos;
    painel::titulo(std::cout, "RELATÓRIO DE TEMPOS (trabalhos concluídos, segundos simulados)");
    if (concluidos.empty()) dica("(nenhum trabalho concluído)");
    else painel::desenharTabelaDeTempos(std::cout, concluidos, calcularResumo(concluidos));
}

// Depois do encerramento: relatório + o que ficou preservado na fila e na DLQ (nada se perde).
void InterfaceTerminal::mostrarRelatorioFinal() {
    mostrarRelatorio();
    const FotoSistema foto = sistema.foto(0);
    std::cout << "   Preservados na fila: " << foto.spooler.fila.size() << "   Na DLQ: " << foto.spooler.dlq.size()
              << "   Páginas impressas: " << foto.paginasImpressas << "\n\n Até a próxima!\n";
}

// Tela de abertura. [C++] R"BANNER( ... )BANNER" é uma raw string com um delimitador próprio ("BANNER"),
// usada porque o desenho tem caracteres como \ e " que, numa string normal, precisariam ser escapados.
void InterfaceTerminal::mostrarBoasVindas() {
    std::cout << cor(cores::AZUL, R"BANNER(
   ____       _       _   _____ _
  |  _ \ _ __(_)_ __ | |_|  ___| | _____      __
  | |_) | '__| | '_ \| __| |_  | |/ _ \ \ /\ / /
  |  __/| |  | | | | | |_|  _| | | (_) \ V  V /
  |_|   |_|  |_|_| |_|\__|_|   |_|\___/ \_/\_/
)BANNER") << '\n';
    std::cout << cor(cores::NEGRITO, "  Simulador de Spooling de Impressão")
              << cor(cores::CINZA, "  ·  Sistemas Operacionais") << "\n\n";
    const Configuracao& c = sistema.configuracao();
    dica("relógio: 1 s simulado = " + decimal(c.msReaisPorSegundoSimulado, 0) + " ms reais · política " +
         nomeDaPolitica(c.politica) + " · capacidade do spool " + std::to_string(c.capacidadeDoSpool));
    dica("o worker-1 já existe (sem impressoras).");
    std::cout << '\n';
    dica("Comece por:  demo   e depois   monitor 20      (ou 'ajuda' para todos os comandos)");
    std::cout << '\n';
}

// "ajuda": lista as seções e os comandos da tabela.
void InterfaceTerminal::mostrarAjuda() {
    for (const Secao& secao : secoes) {
        std::cout << '\n' << cor(cores::NEGRITO, " " + secao.titulo) << '\n';
        for (const Comando& comando : secao.comandos) {
            std::cout << "   " << painel::ajustar(comando.uso(), 44) << cor(cores::CINZA, comando.descricao) << '\n';
        }
    }
    std::cout << '\n';
}

// "config": mostra a configuração em uso.
void InterfaceTerminal::mostrarConfiguracao() {
    const Configuracao& c = sistema.configuracao();
    const auto item = [](const std::string& nome, const std::string& valor) {
        std::cout << "   " << painel::ajustar(nome, 40) << valor << '\n';
    };

    painel::titulo(std::cout, "CONFIGURAÇÃO (definida ao iniciar; veja 'printflow --ajuda')");
    item("Relógio (ms reais por segundo simulado)", decimal(c.msReaisPorSegundoSimulado, 0));
    item("Política de escalonamento", nomeDaPolitica(c.politica));
    item("Capacidade do spool", std::to_string(c.capacidadeDoSpool));
    item("Espera máxima por vaga", segundos(c.esperaMaximaPorVaga));
    item("Limite de falhas (DLQ)", c.limiteDeFalhas > 0 ? std::to_string(c.limiteDeFalhas) : "sem limite");
    item("Intervalo de heartbeat", segundos(c.intervaloHeartbeat));
    item("Atraso para DEGRADED", segundos(c.limiteDegradado));
    item("Timeout para OFFLINE", segundos(c.timeoutOffline));
    item("Heartbeats para recuperar", std::to_string(c.heartbeatsParaRecuperar));
    item("Arquivo de log", c.arquivoDeLog.empty() ? "(desligado)" : c.arquivoDeLog);
    item("Exportação Prometheus", c.arquivoPrometheus.empty() ? "(desligada)" : c.arquivoPrometheus);
    item("Monitoramento", sistema.monitoramento().estaAtivo() ? "ligado" : "DESLIGADO");
}
