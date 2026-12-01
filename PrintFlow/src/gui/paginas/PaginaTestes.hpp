#pragma once
// =============================================================================
// PaginaTestes — executa os cenários de teste da CLI (todos os do catálogo).
//
// Como? Chamando o próprio printflow.exe como OUTRO PROCESSO (QProcess):
//     printflow.exe --cenario 7 --sem-cores
// e mostrando a saída ao vivo. Vantagens:
//   * nenhuma alteração nos cenários (são exatamente os mesmos da CLI);
//   * cada cenário cria o próprio PrintFlow: não interfere na simulação da janela;
//   * se um teste travar, "Cancelar" mata só aquele processo; a GUI segue normal;
//   * QProcess é assíncrono: a tela nunca espera o teste terminar.
// =============================================================================
#include <map>
#include <vector>

#include <QProcess>

#include "gui/paginas/Pagina.hpp"
#include "testes/Cenarios.hpp"

class QLabel;
class QPlainTextEdit;
class QPushButton;
class Tabela;

class PaginaTestes : public Pagina {
    Q_OBJECT
public:
    explicit PaginaTestes(PonteNucleo& ponte, QWidget* pai = nullptr);

    bool executar(int numero);  // 0 = todos; false se já estiver rodando ou sem printflow.exe
    void cancelar();
    bool executando() const;
    int resultado(int numero) const;  // -1 não rodou, 0 falhou, 1 passou, 2 rodando
    QString caminhoDoExecutavel() const;

protected:
    void atualizar(const PacoteDeEstado&, const Historico&) override {}

private:
    void lerSaida();
    void processarLinha(const QString& linha);
    void aoTerminar(int codigo, QProcess::ExitStatus status);
    void atualizarLista();
    void atualizarBotoes();

    QProcess* processo;
    Tabela* lista;
    QPlainTextEdit* saida;
    QPushButton* botaoExecutar;
    QPushButton* botaoTodos;
    QPushButton* botaoCancelar;
    QLabel* situacao;
    std::vector<cenarios::InfoDoCenario> informacoes;
    std::map<int, int> resultados;
    int cenarioAtual = 0;
    QByteArray restoDaSaida;  // pedaço de linha ainda incompleto
};
