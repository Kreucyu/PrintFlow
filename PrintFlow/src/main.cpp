// =====================================================================================================
// ARQUIVO: main.cpp  (ponto de entrada da CLI: o programa printflow.exe)
//
// O QUE FAZ: lê as opções da linha de comando, prepara o console do Windows e escolhe o modo:
//   --ajuda            mostra a ajuda
//   --testes           roda todos os cenários de teste
//   --cenario N        roda um cenário
//   (sem opções)       abre o modo interativo (InterfaceTerminal)
//
// =====================================================================================================
// GUIA RÁPIDO DE C++ PARA QUEM SABE JAVA / C#
// (os comentários marcados com [C++] no projeto explicam cada coisa no lugar onde ela aparece)
// =====================================================================================================
//
// ARQUIVOS
//   .hpp (header) = DECLARA a classe (campos e assinaturas). .cpp = IMPLEMENTA os métodos.
//   #include "x.hpp" ≈ import (mas copia o texto do arquivo).  #pragma once = incluir só uma vez.
//   "Classe::metodo(...) { ... }" no .cpp = corpo do método "metodo" da classe "Classe".
//
// OBJETOS SÃO VALORES (a maior diferença!)
//   Java/C#:  Trabalho b = a;   -> b e a apontam para o MESMO objeto.
//   C++:      Trabalho b = a;   -> b é uma CÓPIA de a (como uma struct do C#).
//   Por isso existem:
//     T&        referência (apelido para um objeto que já existe; não copia)  ≈ "ref" do C#
//     const T&  referência somente-leitura (o jeito comum de passar objetos grandes sem copiar)
//     T*        ponteiro (o endereço do objeto; pode ser nullptr ≈ null); acesso com "->" em vez de "."
//     std::move(x)  "transfere" o conteúdo de x em vez de copiar (otimização; x fica vazio)
//   Criar objeto: "Trabalho t;" já cria (na pilha). Não precisa de "new".
//
// MEMÓRIA (não tem garbage collector)
//   std::unique_ptr<T>  dono único; o objeto morre junto com o ponteiro.         std::make_unique<T>(...)
//   std::shared_ptr<T>  vários donos; o objeto morre quando o último sai (≈ referência Java/C#). std::make_shared<T>(...)
//   ~Classe()           DESTRUTOR: roda sozinho quando o objeto deixa de existir (≈ Dispose/close automático).
//   RAII                "recurso preso à vida do objeto": ex. lock_guard trava no construtor e destrava no
//                       destrutor (≈ o fim do bloco synchronized / lock / using / try-with-resources).
//
// SINTAXE QUE APARECE MUITO
//   auto x = ...;                 ≈ var
//   const                         ≈ final / readonly. No fim de um método ("int f() const") = não altera o objeto.
//   constexpr                     constante de compilação (≈ static final / const)
//   enum class E { A, B };        ≈ enum; uso: E::A
//   struct                        = class com tudo público por padrão (usado para "pacotes de dados")
//   public: / private:            seções (em vez de escrever o modificador em cada membro)
//   Classe(...) : a(x), b(y) {}   lista de inicialização do construtor (≈ this.a = x; this.b = y;)
//   = delete                      proíbe (ex.: proibir copiar um objeto que tem thread)
//   static                        igual ao Java/C#
//   namespace n { }               ≈ package / namespace; "n::f()" chama f de n. "std::" = biblioteca padrão.
//   namespace { }  (sem nome)     visível só neste arquivo (≈ private do arquivo)
//   [&](int x) { return x + 1; }  LAMBDA (≈ x -> x + 1). Entre [] diz o que ela "captura" de fora:
//                                 [&] tudo por referência, [this] o objeto atual, [] nada.
//   template <typename T>         ≈ generics (<T> do Java/C#)
//   std::cout << "texto";         escreve no console (≈ System.out.print / Console.Write)
//
// COLEÇÕES (std::)
//   vector<T> ≈ ArrayList/List      deque<T> ≈ ArrayDeque (fila de duas pontas)
//   map<K,V>  ≈ TreeMap/SortedDictionary      optional<T> ≈ Optional<T> / T?      string ≈ String
//   push_back ≈ add/Add      front()/back() = primeiro/último      begin()/end() = início/"depois do fim"
//   for (const T& x : lista) ≈ for (T x : lista) / foreach (var x in lista)
//
// CONCORRÊNCIA (o que importa para SO)
//   std::thread t(funcao)          cria e INICIA uma thread   ≈ new Thread(funcao).start() / .Start()
//   t.join()                       espera a thread terminar   ≈ thread.join() / thread.Join()
//   std::mutex m                   o "cadeado" de exclusão mútua
//   std::lock_guard<std::mutex> g(m);   trava até o fim do bloco ≈ synchronized(m) { } / lock(m) { }
//   std::unique_lock<std::mutex> u(m);  igual, mas pode destravar/retravar (exigido pela condition_variable)
//   std::condition_variable cv     a fila de espera de um MONITOR:
//       cv.wait(trava, condicao)   ≈ while (!condicao) m.wait();        (Java)  / Monitor.Wait(m)  (C#)
//       cv.notify_one()/notify_all() ≈ m.notify()/m.notifyAll()         (Java)  / Monitor.Pulse/PulseAll (C#)
//   std::counting_semaphore<> s(n) SEMÁFORO contador ≈ java.util.concurrent.Semaphore / SemaphoreSlim
//       s.acquire()  = DOWN / P / wait       s.release() = UP / V / signal      s.try_acquire() = tentar sem esperar
//   std::atomic<int> x             variável atômica ≈ AtomicInteger / Interlocked
//
// ONDE ESTÁ CADA CONCEITO DE SO (procure as marcas "[SO: ...]" nos comentários):
//   [SO: SEMÁFORO]            src/nucleo/Spooler.*  (vagas e trabalhosProntos)
//   [SO: PRODUTOR-CONSUMIDOR] Spooler::enviarTrabalho (produtor) e Spooler::aguardarTrabalhoPronto (consumidor)
//   [SO: MUTEX]               mutexFila (Spooler), mutexRegistro (GerenciadorImpressoras), mutex da Impressora...
//   [SO: MONITOR]             condition_variable: Impressora, GerenciadorImpressoras, Processo, VerificadorDeSaude
//   [SO: THREAD] / [SO: JOIN] Processo, Impressora, Escalonador, VerificadorDeSaude; PrintFlow::encerrar
//   [SO: DEADLOCK]            ordem fixa das travas; exemplo isolado em exemplos/deadlock_didatico.cpp
//   [SO: ESCALONAMENTO]       src/nucleo/Escalonador.*  (FIFO, impressora mais rápida)
//   [SO: INTERRUPÇÃO]         Impressora::imprimirPaginas / interromper
//   [SO: TROCA DE MENSAGENS]  GUI: src/gui/PonteNucleo.*, Coletor.*, Executor.*
//   [SO: PROCESSO]            processo filho + pipe: src/gui/paginas/PaginaTestes.cpp (roda printflow.exe)
//   [SO: TOLERÂNCIA A FALHAS] VerificadorDeSaude (heartbeat/timeout), DLQ no Spooler
//   TESTES QUE PROVAM CADA CONCEITO: src/testes/CenariosBasicos.cpp e CenariosDeRobustez.cpp (mapa no topo)
// =====================================================================================================

#include <exception>
#include <iostream>     // std::cout (saída) e std::cerr (saída de erro)
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "interface/InterfaceTerminal.hpp"
#include "interface/LeituraDeNumeros.hpp"
#include "interface/Painel.hpp"
#include "nucleo/Configuracao.hpp"
#include "testes/Cenarios.hpp"

// [C++] Este bloco só é compilado no Windows (_WIN32). Os "#define" ajustam o windows.h para não criar
//       macros que atrapalham (min/max) e para carregar menos coisa. ENABLE_VIRTUAL_TERMINAL_PROCESSING é
//       a opção que faz o console do Windows entender as cores ANSI.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#endif

namespace {
// Prepara o console do Windows: acentos (UTF-8), cores ANSI e um timer de 1 ms.
void prepararPlataforma() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    HANDLE saida = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD modo = 0;
    if (GetConsoleMode(saida, &modo)) {
        SetConsoleMode(saida, modo | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    // [SO: TIMER] Pede ao Windows a resolução de 1 ms para o timer do sistema. Sem isso, as esperas curtas
    // (sleep, wait_until) podem acordar com até ~15 ms de atraso, o que estragaria as medidas de tempo.
    timeBeginPeriod(1);
#endif
}

// Desfaz o pedido de timer de 1 ms (boa educação com o resto do sistema).
void restaurarPlataforma() {
#ifdef _WIN32
    timeEndPeriod(1);
#endif
}

// Texto da ajuda. [C++] R"( ... )" é uma "raw string": o texto vai exatamente como está, com as quebras
// de linha (≈ text block """ ... """ do Java / @"..." do C#).
void mostrarOpcoes() {
    std::cout << R"(
PrintFlow - Simulador de Spooling de Impressão

Uso: printflow [opções]

Modos:
  (sem opções)               modo interativo
  --testes                   executa todos os cenários e sai (código de saída = nº de falhas)
  --cenario <n>              executa um cenário e sai
  --ajuda                    mostra esta ajuda

Configuração (todas as durações em segundos SIMULADOS; <n> = só inteiros):
  --ms-por-segundo <ms>      ms reais por segundo simulado, 0.001 a 60000 (padrão 100)
  --capacidade <n>           capacidade do spool, 1 a 100000 (padrão 50)
  --espera-vaga <s>          espera máxima por vaga, até 1000000; 0 = rejeita na hora (padrão 5)
  --limite-falhas <n>        falhas até a DLQ; 0 = sem limite (padrão 3)
  --heartbeat <s>            intervalo do heartbeat, 0.001 a 1000000 (padrão 2)
  --degradado <s>            atraso para DEGRADED, 0.001 a 1000000 (padrão 10)
  --timeout <s>              atraso para OFFLINE, 0.001 a 1000000 (padrão 25)
  --sjf                      política SJF experimental (padrão: FIFO)
  --log <arquivo>            grava todos os eventos em arquivo
  --prometheus <arquivo>     exporta métricas periodicamente (formato Prometheus)
  --sem-monitoramento        começa com o monitoramento desligado
  --sem-cores                desliga as cores ANSI

Códigos de saída: 0 = ok, 2 = opção ou valor inválido, 3 = não foi possível iniciar
)";
}

// O resultado da leitura das opções.
struct Opcoes {
    Configuracao config;
    bool mostrarAjuda = false;
    bool rodarTestes = false;
    std::optional<int> cenario;   // vazio = nenhum cenário pedido
};

// Converte texto em número (int ou double) ou lança exceção com uma mensagem clara.
// [C++] "template <typename Numero>" = função GENÉRICA (≈ <T> T converter(...) do Java/C#).
//       Chamada como converter<int>(...) ou converter<double>(...).
template <typename Numero>
Numero converter(const std::string& opcao, const std::string& texto) {
    Numero valor{};
    if (!lerNumero(texto, valor)) throw std::invalid_argument("valor inválido para " + opcao + ": '" + texto + "'");
    return valor;
}

// Lê os argumentos da linha de comando e preenche as Opcoes.
Opcoes lerOpcoes(const std::vector<std::string>& argumentos) {
    Opcoes opcoes;
    Configuracao& config = opcoes.config;   // apelido (referência) para escrever menos

    for (size_t i = 0; i < argumentos.size(); i++) {
        const std::string& opcao = argumentos[i];
        // Lambdas que pegam o PRÓXIMO argumento (o valor da opção) e avançam o índice "i".
        const auto texto = [&] {
            if (i + 1 == argumentos.size()) throw std::invalid_argument("faltou o valor de " + opcao);
            return argumentos[++i];
        };
        const auto inteiro = [&] { return converter<int>(opcao, texto()); };
        const auto real = [&] { return converter<double>(opcao, texto()); };

        if (opcao == "--ajuda" || opcao == "-h" || opcao == "--help") opcoes.mostrarAjuda = true;
        else if (opcao == "--testes") opcoes.rodarTestes = true;
        else if (opcao == "--cenario") opcoes.cenario = inteiro();
        else if (opcao == "--ms-por-segundo") config.msReaisPorSegundoSimulado = real();
        else if (opcao == "--capacidade") config.capacidadeDoSpool = inteiro();
        else if (opcao == "--espera-vaga") config.esperaMaximaPorVaga = real();
        else if (opcao == "--limite-falhas") config.limiteDeFalhas = inteiro();
        else if (opcao == "--heartbeat") config.intervaloHeartbeat = real();
        else if (opcao == "--degradado") config.limiteDegradado = real();
        else if (opcao == "--timeout") config.timeoutOffline = real();
        else if (opcao == "--sjf") config.politica = PoliticaEscalonamento::SJF_EXPERIMENTAL;
        else if (opcao == "--log") config.arquivoDeLog = texto();
        else if (opcao == "--prometheus") config.arquivoPrometheus = texto();
        else if (opcao == "--sem-monitoramento") config.monitoramentoAtivo = false;
        else if (opcao == "--sem-cores") painel::ativarCores(false);
        else throw std::invalid_argument("opção desconhecida: " + opcao + " (use --ajuda)");
    }
    return opcoes;
}

// Executa o modo escolhido e devolve o código de saída do programa.
int executar(const Opcoes& opcoes) {
    if (opcoes.mostrarAjuda) {
        mostrarOpcoes();
        return 0;
    }
    if (opcoes.rodarTestes) return cenarios::executarTodos();          // código = número de falhas
    // [C++] "*opcoes.cenario" = o valor guardado dentro do optional (≈ .get() / .Value).
    if (opcoes.cenario) return cenarios::executar(*opcoes.cenario) ? 0 : 1;

    // Modo interativo.
    InterfaceTerminal terminal(opcoes.config);
    terminal.executar();
    return 0;
}
}

// -----------------------------------------------------------------------------------------------------
// main: onde o programa começa (≈ public static void main(String[] args) / static void Main(string[] args)).
// [C++] argc = quantos argumentos; argv = os argumentos como textos ao estilo C. argv[0] é o nome do
//       programa, por isso a lista começa em argv + 1.
// -----------------------------------------------------------------------------------------------------
int main(int argc, char* argv[]) {
    prepararPlataforma();
    int codigoDeSaida = 0;
    try {
        // {argv + 1, argv + argc} cria um vector<string> com os argumentos (menos o nome do programa).
        codigoDeSaida = executar(lerOpcoes({argv + 1, argv + argc}));
    } catch (const std::invalid_argument& e) {
        // Opção ou valor inválido: mensagem no console de erro e código 2.
        std::cerr << e.what() << '\n';
        codigoDeSaida = 2;
    } catch (const std::exception& e) {
        // Qualquer outro erro (ex.: não conseguiu abrir o arquivo de log): código 3.
        std::cerr << "erro ao executar o PrintFlow: " << e.what() << '\n';
        codigoDeSaida = 3;
    }
    restaurarPlataforma();
    return codigoDeSaida;
}
