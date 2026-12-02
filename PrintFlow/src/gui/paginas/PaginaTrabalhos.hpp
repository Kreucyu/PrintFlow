#pragma once

#include <random>

#include "gui/paginas/Pagina.hpp"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class Tabela;

class PaginaTrabalhos : public Pagina {
    Q_OBJECT
public:
    explicit PaginaTrabalhos(PonteNucleo& ponte, QWidget* pai = nullptr);

    int criarProcesso(const QString& nome, const std::vector<PedidoDeImpressao>& pedidos);
    int gerarCarga(int processos, int trabalhosPorProcesso, int maximoDePaginas);
    void filtrar(const QString& estado, const QString& busca);

    Tabela* tabela() const { return lista; }
    Tabela* tabelaDeProcessos() const { return processos; }

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    void mostrarDetalhes(int idTrabalho);
    void aplicarFiltro();
    void atualizarContador();

    Tabela* lista;
    Tabela* processos;
    QComboBox* filtroDeEstado;
    QLineEdit* busca;
    QLabel* contador;
    QPushButton* botaoProcesso;
    QPushButton* botaoCarga;
    std::vector<TrabalhoImpressao> trabalhos;
    std::mt19937 sorteio{42};
};
