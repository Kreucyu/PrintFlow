#pragma once

#include <vector>

#include "gui/paginas/Pagina.hpp"

class CartaoMetrica;
class FaixaDaFila;
class Tabela;

class PaginaSpool : public Pagina {
    Q_OBJECT
public:
    explicit PaginaSpool(PonteNucleo& ponte, QWidget* pai = nullptr);
    Tabela* tabela() const { return lista; }

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    std::vector<CartaoMetrica*> cartoes;
    FaixaDaFila* faixa;
    Tabela* lista;
};
