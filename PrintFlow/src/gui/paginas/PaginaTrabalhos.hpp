#pragma once
// =============================================================================
// PaginaTrabalhos — todos os trabalhos, em qualquer estado, com filtro e busca.
//
// Um trabalho está sempre em UM lugar no núcleo (fila, uma impressora,
// concluídos ou DLQ). A página junta os quatro lugares da foto, sem repetir
// (a foto é tirada por partes, então um trabalho "em trânsito" poderia
// aparecer em dois lugares por um instante; vale o estado mais avançado).
//
// "Tentativas" = quantas vezes o trabalho foi entregue a uma impressora:
//   interrupções + 1 se está imprimindo ou foi concluído.
//
// Ações: novo processo e gerar carga (PrintFlow::criarProcesso).
// =============================================================================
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
    void filtrar(const QString& estado, const QString& busca);  // estado: "" = todos

    Tabela* tabela() const { return lista; }
    Tabela* tabelaDeProcessos() const { return processos; }

protected:
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

private:
    void mostrarDetalhes(int idTrabalho);
    void aplicarFiltro();

    Tabela* lista;
    Tabela* processos;
    QComboBox* filtroDeEstado;
    QLineEdit* busca;
    QLabel* contador;
    QPushButton* botaoProcesso;
    QPushButton* botaoCarga;
    const Historico* historico = nullptr;
    std::vector<TrabalhoImpressao> trabalhos;  // cópia da última montagem (para os detalhes)
    std::mt19937 sorteio{42};                  // semente fixa: a carga é reproduzível
};
