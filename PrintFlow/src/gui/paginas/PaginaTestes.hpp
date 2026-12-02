// =====================================================================================================
// ARQUIVO: PaginaTestes.hpp
//
// O QUE É: a página que roda os cenários de teste (1 a 24) num PROCESSO separado (printflow.exe) e mostra
// a saída ao vivo. Detalhes e conceitos de SO (processo filho, pipe, kill, exit code) em PaginaTestes.cpp.
// =====================================================================================================
#pragma once

#include <map>

#include <QProcess>

#include "gui/paginas/Pagina.hpp"

class QLabel;
class QPlainTextEdit;
class QPushButton;
class Tabela;

enum class ResultadoDoCenario { NAO_EXECUTADO, RODANDO, PASSOU, FALHOU };

class PaginaTestes : public Pagina {
    Q_OBJECT
public:
    explicit PaginaTestes(PonteNucleo& ponte, QWidget* pai = nullptr);

    bool executar(int numero);
    bool executarTodos();
    void cancelar();
    bool executando() const;
    ResultadoDoCenario resultado(int numero) const;
    QString caminhoDoExecutavel() const;

protected:
    // Esta página não usa as fotos da simulação: o teste tem o seu próprio PrintFlow no outro processo.
    void atualizar(const PacoteDeEstado&) override {}

private:
    bool iniciarProcesso(const QStringList& argumentos, const QString& descricao);
    void lerSaida();
    void processarLinha(const QString& linha);
    void aoTerminar(int codigo, QProcess::ExitStatus status);
    void atualizarLista();
    void atualizarBotoes();

    QProcess* processo;              // o processo filho (printflow.exe)
    Tabela* lista;
    QPlainTextEdit* saida;
    QPushButton* botaoExecutar;
    QPushButton* botaoTodos;
    QPushButton* botaoCancelar;
    QLabel* situacao;
    std::map<int, ResultadoDoCenario> resultados;
    int cenarioAtual = 0;
    QByteArray restoDaSaida;         // pedaço de linha que chegou pelo pipe e ainda não terminou
};
