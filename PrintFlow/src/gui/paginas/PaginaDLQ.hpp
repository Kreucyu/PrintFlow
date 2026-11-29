#pragma once
// =============================================================================
// PaginaDLQ — Dead Letter Queue: trabalhos que falharam vezes demais.
// Ação: reenviar -> PrintFlow::reenviarDaDLQ (precisa de vaga no spool; zera
// as falhas e preserva as páginas já confirmadas).
// =============================================================================
#include "gui/paginas/Pagina.hpp"

class PainelDetalhes;
class QPushButton;
class Tabela;

class PaginaDLQ : public Pagina {
    Q_OBJECT
public:
    explicit PaginaDLQ(PonteNucleo& ponte, QWidget* pai = nullptr);
    int reenviar(int idTrabalho);
    Tabela* tabela() const { return lista; }

protected:
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

private:
    void atualizarDetalhes();

    Tabela* lista;
    PainelDetalhes* detalhes;
    QPushButton* botaoReenviar;
    const Historico* historico = nullptr;
};
