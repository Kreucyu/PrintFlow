#pragma once
// =============================================================================
// PaginaImpressoras — lista, detalhes e administração das impressoras.
//
// Ações (todas existem no núcleo; nada foi inventado):
//   adicionar        -> PrintFlow::adicionarImpressora
//   remover          -> PrintFlow::removerImpressora(id, false)  interrompe na hora
//   remover graciosa -> PrintFlow::removerImpressora(id, true)   termina o trabalho atual
//   simular falha    -> PrintFlow::falharImpressora              interrompe (conta para a DLQ)
//   reparar          -> PrintFlow::repararImpressora
// Os métodos de ação são públicos: os botões e o autoteste usam os mesmos.
// =============================================================================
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
    int idSelecionado() const;

protected:
    void atualizar(const PacoteDeEstado& pacote, const Historico& historico) override;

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
    const Historico* historico = nullptr;  // pertence à JanelaPrincipal (vive mais que a página)
};
