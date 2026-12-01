#pragma once
// =============================================================================
// PaginaEventos — o log em tempo real (mais recentes primeiro), com filtros por
// categoria e busca. A categoria vem do núcleo (categoriaDoEvento), então a
// CLI e a GUI classificam os eventos da mesma forma.
// =============================================================================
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
    void mostrarCategoria(CategoriaEvento categoria, bool mostrar);  // mesmo efeito do botão (autoteste)
    Tabela* tabela() const { return lista; }

protected:
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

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
    long long perdidos = 0;     // pelo núcleo
    long long descartados = 0;  // pela GUI
};
