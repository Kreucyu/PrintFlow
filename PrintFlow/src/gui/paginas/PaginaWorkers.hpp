// =====================================================================================================
// ARQUIVO: PaginaWorkers.hpp
//
// O QUE É: a página "Workers" (máquinas que hospedam impressoras e mandam heartbeats). Conceitos de SO
// em PaginaWorkers.cpp ([SO: TOLERÂNCIA A FALHAS], [SO: ESTADOS] ONLINE/DEGRADED/OFFLINE/RECOVERING).
// =====================================================================================================
#pragma once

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

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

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
};
