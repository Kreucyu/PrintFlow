// =====================================================================================================
// ARQUIVO: main_gui.cpp
//
// O QUE É: o ponto de entrada da versão GRÁFICA (printflow_gui.exe). Equivale ao "public static void
// main" do Java / "static void Main" do C#. Ele:
//   1) lê as opções da linha de comando (--autoteste, --capturas, --relatorio);
//   2) cria a aplicação Qt e aplica o tema;
//   3) no modo normal: cria a PonteNucleo e a janela, e entra no LAÇO DE EVENTOS (aplicacao.exec());
//      no modo autoteste: roda os testes da GUI sem mostrar janela.
//
// CONCEITOS DE SO:
//   [SO: THREAD] a thread que roda este main vira a "thread da GUI" (thread principal). O Qt exige que
//                janelas só sejam mexidas por ela. Por isso o núcleo roda em outras threads.
//   [SO: TROCA DE MENSAGENS] aplicacao.exec() é um laço infinito: "pega a próxima mensagem (clique,
//                tecla, pacote do Coletor, resposta do Executor) e trata". Termina quando a janela fecha.
//   [SO: TIMER] timeBeginPeriod(1): a mesma explicação de src/main.cpp (timer do Windows com 1 ms).
// =====================================================================================================
#include <cstdio>

#include <QApplication>
#include <QStringList>

#include "gui/Autoteste.hpp"
#include "gui/JanelaPrincipal.hpp"
#include "gui/PonteNucleo.hpp"
#include "gui/Tema.hpp"

// [C++] "#ifdef _WIN32" = este trecho só é compilado no Windows (o pré-processador corta o resto).
// NOMINMAX e WIN32_LEAN_AND_MEAN deixam o <windows.h> mais "enxuto" e evitam conflito com std::min/max.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

// [C++] argc = quantidade de argumentos; argv = os argumentos (≈ String[] args). argv[0] é o nome do exe.
int main(int argc, char* argv[]) {
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    bool autoteste = false;
    QString pastaDeCapturas;
    QString arquivoDeRelatorio = "autoteste_gui.txt";
    for (int i = 1; i < argc; i++) {
        QString opcao = QString::fromLocal8Bit(argv[i]);
        if (opcao == "--autoteste") autoteste = true;
        else if (opcao == "--capturas" && i + 1 < argc) pastaDeCapturas = QString::fromLocal8Bit(argv[++i]);
        else if (opcao == "--relatorio" && i + 1 < argc) arquivoDeRelatorio = QString::fromLocal8Bit(argv[++i]);
    }
    if (autoteste) {
        // "offscreen" = o Qt desenha as janelas na memória, sem mostrar nada na tela (bom para testes).
        qputenv("QT_QPA_PLATFORM", "offscreen");

        // Manda as mensagens de log do Qt para o stderr, para aparecerem no relatório do teste.
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& mensagem) {
            std::fprintf(stderr, "%s\n", mensagem.toLocal8Bit().constData());
            std::fflush(stderr);
        });
#ifdef _WIN32
        // Em caso de erro grave, não abrir janelas de diálogo do Windows (o teste não pode travar nelas).
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    }

    QApplication aplicacao(argc, argv);
    QApplication::setApplicationName("PrintFlow");
    tema::aplicar(aplicacao);   // cores e fontes (ver Tema.cpp)

    int codigo = 0;
    if (autoteste) {
        codigo = executarAutoteste(pastaDeCapturas, arquivoDeRelatorio);
    } else {
        // [C++] Objetos criados assim (sem new) vivem até o fim deste bloco { } e são destruídos
        //       automaticamente na ordem INVERSA: primeiro a janela, depois a ponte (RAII).
        PonteNucleo ponte;
        JanelaPrincipal janela(ponte);
        ponte.iniciar(Configuracao{});   // cria as threads Executor e Coletor e a 1ª simulação
        janela.show();
        codigo = aplicacao.exec();       // laço de eventos: só volta quando o programa vai fechar
    }

#ifdef _WIN32
    timeEndPeriod(1);   // devolve a resolução normal do timer do Windows
#endif
    return codigo;
}
