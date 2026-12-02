// =====================================================================================================
// ARQUIVO: PaginaSpool.hpp
//
// O QUE É: a página "Spool (fila)": cartões com capacidade/ocupação, o desenho da fila e a tabela dos
// trabalhos esperando. Só leitura (não tem botões). Conceitos de SO em PaginaSpool.cpp
// ([SO: SPOOLING], [SO: SEMÁFORO], [SO: PRODUTOR-CONSUMIDOR]).
// =====================================================================================================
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
