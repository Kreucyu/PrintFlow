#pragma once
// =============================================================================
// PaginaSpool — a fila FIFO do spool.
//
// Mostra a fila NA ORDEM DO NÚCLEO (a tabela não deixa reordenar), a faixa
// visual "sai primeiro ◀ ... ◀ entra aqui", e os números de ocupação (o
// semáforo 'vagas'). A GUI não mexe na fila: só observa.
// =============================================================================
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
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

private:
    std::vector<CartaoMetrica*> cartoes;
    FaixaDaFila* faixa;
    Tabela* lista;
};
