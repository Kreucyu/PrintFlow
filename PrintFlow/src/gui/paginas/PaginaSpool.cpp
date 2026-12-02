// =====================================================================================================
// ARQUIVO: PaginaSpool.cpp
//
// O QUE É: a página "Spool (fila)": mostra o BUFFER do produtor-consumidor por dentro.
//
// CONCEITOS DE SO:
//   [SO: SPOOLING] o spool é a área onde os trabalhos esperam a impressora (ela é lenta; os processos
//   não precisam esperar por ela, só entregam o trabalho e seguem).
//   [SO: SEMÁFORO] "Capacidade" = valor INICIAL do semáforo "vagas". "Ocupação" = vagas em uso
//   (capacidade - valor atual de "vagas"). Um trabalho segura a vaga desde que entra até ser concluído
//   (ou ir para a DLQ); por isso a ocupação conta a fila + os que estão imprimindo.
//   [SO: PRODUTOR-CONSUMIDOR] a fila em PRONTO é o buffer; a ordem mostrada é a ordem de saída (FIFO).
// =====================================================================================================
#include "gui/paginas/PaginaSpool.hpp"

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/FaixaDaFila.hpp"
#include "gui/componentes/Tabela.hpp"

PaginaSpool::PaginaSpool(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    auto* painelDeCartoes = criarPainelDeCartoes({"Capacidade", "Ocupação atual", "Pico de ocupação", "Aguardando na fila",
                                                  "Pico da fila", "Devolvidos à fila"},
                                                 cartoes, this);

    faixa = new FaixaDaFila(this);

    lista = new Tabela({"Posição", "ID", "Arquivo", "Processo", "Páginas", "Restantes", "Chegada", "Esperando há",
                        "Estado", "Interrupções"},
                       this);
    lista->permitirOrdenacao(false);
    lista->definirMensagemVazia("Fila vazia: nenhum trabalho esperando impressora.");
    lista->definirColunas({112, 50, 200, 96, 66, 80, 90, 104, 90, 96}, 2);

    auto* layout = criarLayout();
    layout->addWidget(painelDeCartoes);
    layout->addWidget(faixa);
    layout->addWidget(criarTextoFraco(
        "A capacidade é o valor inicial do semáforo 'vagas': um trabalho ocupa a vaga do momento em que entra no "
        "spool até ser concluído (ou ir para a DLQ). Trabalhos interrompidos voltam na posição da sua ordem de "
        "chegada (normalmente a frente), com as páginas que faltam.", this));
    layout->addWidget(lista, 1);
}

void PaginaSpool::atualizar(const PacoteDeEstado& pacote) {
    const FotoSpooler& spool = pacote.foto.spooler;
    const Metricas& m = pacote.metricas;
    double ocupacao = spool.capacidade > 0 ? static_cast<double>(spool.ocupacao) / spool.capacidade : 0.0;
    QColor corOcupacao = ocupacao >= 0.9 ? tema::VERMELHO : ocupacao >= 0.7 ? tema::AMARELO : QColor();

    cartoes[0]->definir(QString::number(spool.capacidade), "valor inicial do semáforo 'vagas'");
    cartoes[1]->definir(QString("%1 / %2").arg(spool.ocupacao).arg(spool.capacidade),
                        qporcento(ocupacao) + " · fila + imprimindo", corOcupacao);
    cartoes[2]->definir(QString::number(spool.picoDeOcupacao), "maior ocupação já vista");
    cartoes[3]->definir(QString::number(spool.fila.size()), "trabalhos em PRONTO");
    cartoes[4]->definir(QString::number(spool.picoDaFila), "maior fila já vista");
    cartoes[5]->definir(QString::number(m.devolvidos), "interrompidos que voltaram", m.devolvidos > 0 ? tema::LARANJA : QColor());

    std::vector<ItemDaFila> itens;
    std::vector<LinhaDaTabela> linhas;
    for (size_t i = 0; i < spool.fila.size(); i++) {
        const TrabalhoImpressao& t = spool.fila[i];
        const bool retomado = t.interrupcoes > 0;
        itens.push_back({qtrabalho(t.id), QString("%1 pág").arg(t.paginasRestantes), retomado});
        const bool proximo = i == 0;
        linhas.push_back({QString::number(t.id),
                          {celulaTexto(proximo ? QString("1º  ▶ próximo") : QString("%1º").arg(i + 1),
                                       proximo ? tema::AZUL : QColor(), proximo),
                           celulaTexto(qtrabalho(t.id), QColor(), true),
                           celulaTexto(qtexto(t.nomeArquivo)),
                           celulaTexto(qtexto(t.nomeProcesso)),
                           celulaInteiro(t.totalPaginas),
                           celulaInteiro(t.paginasRestantes, retomado ? tema::LARANJA : QColor()),
                           celulaNumero(t.chegada, qinstante(t.chegada)),
                           celulaNumero(pacote.foto.agora - t.entrouNaFilaEm, qsegundos(pacote.foto.agora - t.entrouNaFilaEm)),
                           celulaTexto(nomeDoEstado(t.estado), tema::corDoTrabalho(t.estado)),
                           celulaInteiro(t.interrupcoes, retomado ? tema::LARANJA : QColor())}});
    }
    faixa->definirItens(std::move(itens));
    lista->atualizar(std::move(linhas));
}
