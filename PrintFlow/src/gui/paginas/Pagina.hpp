#pragma once
// =============================================================================
// Pagina — base de todas as páginas da janela (Dashboard, Impressoras...).
//
// Contrato simples:
//   receber(pacote, historico)    a janela chama com a foto mais recente,
//                                 SEMPRE na thread da GUI; a página guarda a
//                                 foto e chama atualizar(), que só redesenha.
//   pedir(descricao, acao)        a página pede algo ao núcleo; a ação roda na
//                                 thread do Executor (nunca aqui).
//
// Uma página nunca guarda ponteiro para objetos do núcleo: só ids e cópias
// (o último pacote). Se uma impressora sumir, o comando com o id dela apenas
// volta com "não encontrada".
// =============================================================================
#include <QWidget>

#include "gui/Historico.hpp"
#include "gui/PonteNucleo.hpp"

class QLabel;
class QPushButton;
class QHBoxLayout;

class Pagina : public QWidget {
    Q_OBJECT
public:
    Pagina(PonteNucleo& ponte, QWidget* pai = nullptr) : QWidget(pai), ponte(ponte) {}

    // Chamado pela JanelaPrincipal com a foto mais recente (só se a página estiver visível).
    void receber(const PacotePtr& pacote, const Historico& historico) {
        ultimo = pacote;
        if (pacote) atualizar(*pacote, historico);
    }

protected:
    // Cada página redesenha a partir da foto (cópias): nada aqui toca o núcleo.
    virtual void atualizar(const PacoteDeEstado& pacote, const Historico& historico) = 0;

    // Envia um comando para o núcleo (assíncrono: volta na hora).
    int pedir(const QString& descricao, AcaoDeComando acao) { return ponte.enviarComando(descricao, std::move(acao)); }

    bool simulacaoAtiva() const { return ultimo && !ultimo->simulacaoEncerrada; }

    // Ferramentas para montar telas com a mesma aparência.
    static QPushButton* criarBotao(const QString& texto, const QString& tipo, QWidget* pai);
    static QLabel* criarTituloDeSecao(const QString& texto, QWidget* pai);
    static QLabel* criarTextoFraco(const QString& texto, QWidget* pai);

    PonteNucleo& ponte;
    PacotePtr ultimo;  // última foto recebida (cópias; seguro guardar)
};
