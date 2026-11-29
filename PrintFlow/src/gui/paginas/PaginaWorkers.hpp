#pragma once
// =============================================================================
// PaginaWorkers — lista, detalhes e administração dos Worker Nodes simulados.
//
// Ações (todas existem no núcleo):
//   adicionar     -> PrintFlow::adicionarWorker
//   remover       -> PrintFlow::removerWorker (trabalhos voltam à fila, sem contar falha)
//   simular falha -> PrintFlow::simularFalhaDoWorker (para de mandar heartbeat)
//   recuperar     -> PrintFlow::recuperarWorker (volta a mandar heartbeat)
// Quem muda o ESTADO (ONLINE/DEGRADED/OFFLINE/RECOVERING) é o VerificadorDeSaude
// do núcleo, com base no heartbeat. A GUI só mostra.
// =============================================================================
#include "gui/paginas/Pagina.hpp"

class PainelDetalhes;
class QPushButton;
class Tabela;

class PaginaWorkers : public Pagina {
    Q_OBJECT
public:
    explicit PaginaWorkers(PonteNucleo& ponte, QWidget* pai = nullptr);

    int adicionar(const QString& nome);
    int remover(int idWorker);
    int simularFalha(int idWorker);
    int recuperar(int idWorker);

    Tabela* tabela() const { return lista; }
    int idSelecionado() const;

protected:
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

private:
    void atualizarBotoes();
    void atualizarDetalhes();
    const FotoWorker* workerSelecionado() const;

    Tabela* lista;
    PainelDetalhes* detalhes;
    QPushButton* botaoAdicionar;
    QPushButton* botaoRemover;
    QPushButton* botaoFalha;
    QPushButton* botaoRecuperar;
    const Historico* historico = nullptr;
};
