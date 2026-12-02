#pragma once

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
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    void atualizarDetalhes();

    Tabela* lista;
    PainelDetalhes* detalhes;
    QPushButton* botaoReenviar;
};
