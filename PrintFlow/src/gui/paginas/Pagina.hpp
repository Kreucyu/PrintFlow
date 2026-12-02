// =====================================================================================================
// ARQUIVO: Pagina.hpp
//
// O QUE É: a CLASSE-BASE ABSTRATA de todas as páginas da GUI (Dashboard, Impressoras, Workers, Spool,
// Trabalhos, DLQ, Eventos, Testes). ≈ uma "abstract class Pagina extends JPanel" do Java.
// Cada página filha só precisa implementar atualizar(pacote): "desenhe-se a partir desta foto".
//
// CONCEITOS DE SO:
//   [SO: TROCA DE MENSAGENS] toda página LÊ uma foto (o pacote) e PEDE ações com pedir(...), que vira
//   uma mensagem para a thread Executor. Nenhuma página toca o núcleo diretamente.
// =====================================================================================================
#pragma once

#include <functional>
#include <initializer_list>
#include <vector>

#include <QStringList>
#include <QWidget>

#include "gui/Historico.hpp"
#include "gui/PonteNucleo.hpp"

class CartaoMetrica;
class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSplitter;
class QVBoxLayout;
class Tabela;

class Pagina : public QWidget {
    Q_OBJECT
public:
    Pagina(PonteNucleo& ponte, QWidget* pai = nullptr) : QWidget(pai), ponte(ponte) {}

    // Chamado pela JanelaPrincipal quando chega um pacote (só para a página visível) ou quando o
    // usuário abre a página. Guarda o pacote e o histórico e chama o atualizar() da página filha.
    void receber(const PacotePtr& pacote, const Historico& novoHistorico) {
        ultimo = pacote;
        historico = &novoHistorico;
        atualizar(*pacote);
    }

protected:
    // [C++] "virtual ... = 0" = método ABSTRATO (≈ "abstract void atualizar(...)" do Java/C#).
    //       Toda página filha é obrigada a implementar.
    virtual void atualizar(const PacoteDeEstado& pacote) = 0;

    // Envia um comando para o núcleo (vira mensagem para a thread Executor). Devolve o número do pedido.
    int pedir(const QString& descricao, AcaoDeComando acao) { return ponte.enviarComando(descricao, std::move(acao)); }
    // Versão simplificada: a ação devolve true/false e as mensagens de sucesso/falha já vêm prontas.
    int pedir(const QString& descricao, const QString& sucesso, const QString& falha,
              std::function<bool(PrintFlow&)> acao);
    // Liga um botão a uma ação que recebe o id da linha selecionada na tabela.
    void aoClicar(QPushButton* botao, Tabela* tabela, std::function<void(int)> acao);
    bool simulacaoAtiva() const { return ultimo && !ultimo->simulacaoEncerrada; }

    // Funções "fábrica" para criar peças visuais com o estilo padrão (static = não dependem da página).
    static QPushButton* criarBotao(const QString& texto, const QString& tipo, QWidget* pai);
    static QLabel* criarTituloDeSecao(const QString& texto, QWidget* pai);
    static QLabel* criarTextoFraco(const QString& texto, QWidget* pai);
    // [C++] std::initializer_list permite chamar com uma lista entre chaves: criarBarra({b1, b2, b3}).
    static QHBoxLayout* criarBarra(std::initializer_list<QPushButton*> botoes);
    static QFrame* criarPainel(QWidget* pai);
    static QFrame* criarPainelDeCartoes(const QStringList& titulos, std::vector<CartaoMetrica*>& cartoes, QWidget* pai);
    static QSplitter* criarDivisor(Qt::Orientation orientacao, QWidget* principal, QWidget* secundario);
    QVBoxLayout* criarLayout();

    PonteNucleo& ponte;
    PacotePtr ultimo;                      // a foto mais recente recebida
    const Historico* historico = nullptr;  // ponteiro para o histórico da janela (não é dono dele)
};
