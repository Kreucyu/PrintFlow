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
        qputenv("QT_QPA_PLATFORM", "offscreen");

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
        PonteNucleo ponte;
        JanelaPrincipal janela(ponte);
        ponte.iniciar(Configuracao{});
        janela.show();
        codigo = aplicacao.exec();
    }

#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return codigo;
}
