// =============================================================================
// main_gui.cpp — ponto de entrada da interface gráfica (Qt 6 Widgets).
//
//   printflow_gui                           abre a janela
//   printflow_gui --autoteste [--capturas <pasta>] [--relatorio <arquivo>]
//
// A CLI (printflow.exe) continua existindo e não depende de nada daqui.
// =============================================================================
#include <cstdio>

#include <QApplication>
#include <QStringList>

#include "gui/Autoteste.hpp"
#include "gui/JanelaPrincipal.hpp"
#include "gui/PonteNucleo.hpp"
#include "gui/Tema.hpp"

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

int main(int argc, char* argv[]) {
#ifdef _WIN32
    timeBeginPeriod(1);  // relógio da simulação mais preciso (igual à CLI)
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
        // A janela é desenhada "fora da tela" (sem precisar de monitor).
        qputenv("QT_QPA_PLATFORM", "offscreen");
        // Nenhuma caixa de diálogo de erro: num teste automático ninguém clicaria
        // nela e o processo ficaria parado. As mensagens vão para o stderr.
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& mensagem) {
            std::fprintf(stderr, "%s\n", mensagem.toLocal8Bit().constData());
            std::fflush(stderr);
        });
#ifdef _WIN32
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    }

    QApplication aplicacao(argc, argv);
    QApplication::setApplicationName("PrintFlow");
    tema::aplicar(aplicacao);

    int codigo = 0;
    if (autoteste) {
        codigo = executarAutoteste(pastaDeCapturas, arquivoDeRelatorio);
    } else {
        // A ponte é criada ANTES da janela e destruída DEPOIS dela.
        PonteNucleo ponte;
        JanelaPrincipal janela(ponte);
        ponte.iniciar(Configuracao{});  // 1ª simulação: mesmos padrões da CLI (1 s = 100 ms)
        janela.show();
        codigo = aplicacao.exec();
    }

#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return codigo;
}
