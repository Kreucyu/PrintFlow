#include "gui/paginas/PaginaSpool.hpp"

#include <QGridLayout>
#include <QLabel>
#include <QVBoxLayout>

#include "gui/FormatoGui.hpp"
#include "gui/Tema.hpp"
#include "gui/componentes/CartaoMetrica.hpp"
#include "gui/componentes/FaixaDaFila.hpp"
#include "gui/componentes/Tabela.hpp"

PaginaSpool::PaginaSpool(PonteNucleo& p, QWidget* pai) : Pagina(p, pai) {
    auto* grade = new QGridLayout();
    grade->setSpacing(12);
    const char* titulos[] = {"Capacidade", "Ocupação atual", "Pico de ocupação", "Aguardando na fila", "Pico da fila",
                             "Devolvidos à fila"};
    for (int i = 0; i < 6; i++) {
        cartoes.push_back(new CartaoMetrica(titulos[i], this));
        grade->addWidget(cartoes.back(), 0, i);
        grade->setColumnStretch(i, 1);
    }

    faixa = new FaixaDaFila(this);

    lista = new Tabela({"Posição", "ID", "Arquivo", "Processo", "Páginas", "Restantes", "Chegada", "Esperando há",
                        "Estado", "Interrupções"},
                       this);
    lista->permitirOrdenacao(false);  // a ordem é a do núcleo (FIFO): não deixamos reordenar
    lista->definirMensagemVazia("Fila vazia: nenhum trabalho esperando impressora.");
    const int larguras[] = {120, 64, 200, 130, 80, 90, 110, 120, 110, 100};
    for (int i = 0; i < 10; i++) lista->definirLarguraDaColuna(i, larguras[i]);
    lista->definirColunaElastica(2);  // "Arquivo"

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 20);
    layout->setSpacing(12);
    layout->addLayout(grade);
    layout->addWidget(faixa);
    layout->addWidget(criarTextoFraco(
        "A capacidade é o valor inicial do semáforo 'vagas': um trabalho ocupa a vaga do momento em que entra no "
        "spool até ser concluído (ou ir para a DLQ). Trabalhos interrompidos voltam na posição da sua ordem de "
        "chegada (normalmente a frente), com as páginas que faltam.", this));
    layout->addWidget(lista, 1);
}

void PaginaSpool::atualizar(const PacoteDeEstado& pacote, const Historico&) {
    const FotoSpooler& spool = pacote.foto.spooler;
    const Metricas& m = pacote.metricas;
    double ocupacao = spool.capacidade > 0 ? static_cast<double>(spool.ocupacao) / spool.capacidade : 0.0;
    QColor corOcupacao = ocupacao >= 0.9 ? tema::VERMELHO : ocupacao >= 0.7 ? tema::AMARELO : tema::VERDE;

    cartoes[0]->definir(QString::number(spool.capacidade), "valor inicial do semáforo 'vagas'", tema::AZUL);
    cartoes[1]->definir(QString("%1 / %2").arg(spool.ocupacao).arg(spool.capacidade),
                        qporcento(ocupacao) + " · fila + imprimindo", corOcupacao);
    cartoes[2]->definir(QString::number(spool.picoDeOcupacao), "maior ocupação já vista", tema::ROXO);
    cartoes[3]->definir(QString::number(spool.fila.size()), "trabalhos em PRONTO", tema::AMARELO);
    cartoes[4]->definir(QString::number(spool.picoDaFila), "maior fila já vista", tema::ROXO);
    cartoes[5]->definir(QString::number(m.devolvidos), "interrompidos que voltaram", m.devolvidos > 0 ? tema::LARANJA : tema::CINZA);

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
                           celulaNumero(t.totalPaginas, QString::number(t.totalPaginas)),
                           celulaNumero(t.paginasRestantes, QString::number(t.paginasRestantes),
                                        retomado ? tema::LARANJA : QColor()),
                           celulaNumero(t.chegada, qinstante(t.chegada)),
                           celulaNumero(pacote.foto.agora - t.entrouNaFilaEm, qsegundos(pacote.foto.agora - t.entrouNaFilaEm)),
                           celulaTexto(nomeDoEstado(t.estado), tema::corDoTrabalho(t.estado), true),
                           celulaNumero(t.interrupcoes, QString::number(t.interrupcoes), retomado ? tema::LARANJA : QColor())}});
    }
    faixa->definirItens(std::move(itens));
    lista->atualizar(std::move(linhas));
}
