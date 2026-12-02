// =====================================================================================================
// ARQUIVO: PaginaEventos.hpp
//
// O QUE É: a página "Eventos": o LOG do sistema (tudo o que aconteceu, do mais novo para o mais antigo),
// com filtro por categoria e busca. Conceitos de SO em PaginaEventos.cpp.
// =====================================================================================================
#pragma once

#include <set>
#include <vector>

#include "gui/paginas/Pagina.hpp"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class Tabela;

class PaginaEventos : public Pagina {
    Q_OBJECT
public:
    explicit PaginaEventos(PonteNucleo& ponte, QWidget* pai = nullptr);
    void mostrarCategoria(CategoriaEvento categoria, bool mostrar);
    Tabela* tabela() const { return lista; }

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    void aplicarFiltro();

    Tabela* lista;
    std::vector<std::pair<CategoriaEvento, QPushButton*>> chips;
    std::set<QString> categoriasVisiveis;
    QLineEdit* busca;
    QCheckBox* seguir;
    QLabel* contador;
    long long ultimaSequenciaMostrada = -1;
    int simulacaoMostrada = 0;
    size_t totalDeEventos = 0;
    long long perdidos = 0;
    long long descartados = 0;
};
