// =====================================================================================================
// ARQUIVO: PaginaImpressoras.hpp
//
// O QUE É: a página "Impressoras": tabela com todas as impressoras, botões de ação e painel de detalhes
// com o gráfico de utilização da impressora selecionada.
//
// CONCEITOS DE SO:
//   [SO: THREAD] cada impressora é uma thread CONSUMIDORA no núcleo. Adicionar = criar a thread;
//   remover = parar a thread e fazer join.
//   [SO: INTERRUPÇÃO] "Remover" (imediata) e "Simular falha" interrompem o trabalho atual, que volta à
//   fila com as páginas que faltam [SO: CHECKPOINT]. "Remover (graciosa)" deixa terminar o trabalho.
//   [SO: ESTADOS] DISPONIVEL -> IMPRIMINDO -> DISPONIVEL; COM_FALHA até "Reparar"; ENCERRANDO na remoção.
// =====================================================================================================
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

    // Cada ação envia um comando para a thread Executor e devolve o número do pedido (usado pelo Autoteste).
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
