#pragma once

#include "gui/paginas/Pagina.hpp"

class GraficoLinha;
class PainelDetalhes;
class QPushButton;
class Tabela;

class PaginaImpressoras : public Pagina {
    Q_OBJECT
public:
    explicit PaginaImpressoras(PonteNucleo& ponte, QWidget* pai = nullptr);

    int adicionar(const QString& nome, double velocidade, int idWorker);
    int remover(int idImpressora, bool graciosa);
    int simularFalha(int idImpressora);
    int reparar(int idImpressora);

    Tabela* tabela() const { return lista; }

protected:
    void atualizar(const PacoteDeEstado& pacote) override;

private:
    void atualizarBotoes();
    void atualizarDetalhes();
    const FotoImpressora* impressoraSelecionada(const FotoWorker** worker = nullptr) const;

    Tabela* lista;
    PainelDetalhes* detalhes;
    GraficoLinha* graficoDeUtilizacao;
    QPushButton* botaoAdicionar;
    QPushButton* botaoRemover;
    QPushButton* botaoGraciosa;
    QPushButton* botaoFalha;
    QPushButton* botaoReparar;
};
