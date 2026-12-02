#include <algorithm>
#include <cmath>
#include <random>
#include <set>

#include "nucleo/Formatacao.hpp"
#include "simulacao/SimulacaoDeterministica.hpp"
#include "testes/Ferramentas.hpp"

namespace cenarios {
namespace {
bool idsEmOrdem(const std::vector<TrabalhoImpressao>& trabalhos) {
    for (size_t i = 0; i < trabalhos.size(); i++) {
        if (trabalhos[i].id != static_cast<int>(i) + 1) return false;
    }
    return true;
}

void impressaoNormal(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(50.0));

    v.passo("Impressora A (2 pág/s); o processo P1 envia 'relatorio.pdf' com 10 páginas");
    sistema.adicionarImpressora("A", 2.0);
    sistema.criarProcesso("P1", {{"relatorio.pdf", 10}});
    sistema.esperarConcluidos(1);

    const FotoSistema foto = sistema.foto();
    const auto t = acharTrabalho(foto.spooler.concluidos, "relatorio.pdf");
    v.verificar(t.has_value(), "o trabalho foi concluído");
    if (!t) return;
    v.verificar(t->estado == EstadoTrabalho::CONCLUIDO && t->paginasRestantes == 0,
                "ciclo PRONTO -> IMPRIMINDO -> CONCLUIDO com 0 páginas restantes");
    v.verificar(t->impressora == "A", "foi impresso pela impressora A");
    v.verificar(proximo(t->tempoDeEspera(), 0.0, 0.5),
                "espera ≈ 0 s, pois a impressora estava livre (medido: " + segundos(t->tempoDeEspera()) + ")");
    v.verificar(proximo(t->tempoDeRetorno(), 5.0, 0.5),
                "retorno ≈ 5 s = 10 pág ÷ 2 pág/s (medido: " + decimal(t->tempoDeRetorno(), 2) + " s)");
    v.verificar(foto.paginasImpressas == 10, "10 páginas confirmadas no total");
}

void multiplosProcessos(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("1 impressora (4 pág/s); 4 processos (threads) enviam 3 trabalhos cada, AO MESMO TEMPO");
    sistema.adicionarImpressora("Unica", 4.0);
    for (int p = 1; p <= 4; p++) {
        const std::string nome = "P" + std::to_string(p);
        sistema.criarProcesso(nome, criarLote(nome, 3, 2));
    }
    const bool terminou = sistema.esperarConcluidos(12);

    const FotoSistema foto = sistema.foto();
    v.verificar(terminou && foto.spooler.fila.empty(),
                "os 12 trabalhos foram concluídos e a fila terminou vazia (nenhum perdido)");
    v.verificar(idsEmOrdem(foto.spooler.concluidos),
                "ids únicos de 1 a 12 e FIFO: a ordem de conclusão é igual à ordem de chegada");
    v.verificar(std::all_of(foto.processos.begin(), foto.processos.end(),
                            [](const FotoProcesso& p) { return p.enviados == 3; }),
                "cada processo teve seus 3 trabalhos aceitos pelo spool");
}

void multiplasImpressoras(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("3 impressoras de 2 pág/s consomem a MESMA fila; P1 envia 9 trabalhos de 4 páginas");
    for (const char* nome : {"A", "B", "C"}) sistema.adicionarImpressora(nome, 2.0);
    sistema.criarProcesso("P1", criarLote("lote", 9, 4));
    v.verificar(sistema.esperarConcluidos(9), "os 9 trabalhos foram concluídos");

    int paginas = 0;
    bool todasTrabalharam = true;
    const FotoSistema foto = sistema.foto();
    for (const FotoImpressora& impressora : foto.workers.front().impressoras) {
        v.info(impressora.nome + ": " + std::to_string(impressora.trabalhosConcluidos) + " trabalho(s)");
        paginas += impressora.paginasImpressas;
        todasTrabalharam = todasTrabalharam && impressora.trabalhosConcluidos > 0;
    }
    v.verificar(todasTrabalharam, "as três impressoras receberam trabalho da fila compartilhada");
    v.verificar(paginas == 36 && foto.paginasImpressas == 36,
                "36 páginas no total: nenhum trabalho foi impresso por duas impressoras");
}

void impressoraMaisRapida(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("'Lenta' (1 pág/s) cadastrada ANTES de 'Rapida' (4 pág/s); as duas livres; chega 1 trabalho");
    sistema.adicionarImpressora("Lenta", 1.0);
    sistema.adicionarImpressora("Rapida", 4.0);
    sistema.criarProcesso("P1", {{"unico.pdf", 8}});
    sistema.esperarConcluidos(1);
    const auto unico = acharTrabalho(sistema.foto().spooler.concluidos, "unico.pdf");
    v.verificar(unico && unico->impressora == "Rapida",
                "com duas livres, a MAIS RÁPIDA pegou o trabalho (mesmo tendo sido cadastrada depois)");

    v.passo("Agora chegam 'grande.pdf' (40 pág) e logo depois 'pequeno.pdf' (2 pág)");
    sistema.criarProcesso("P2", {{"grande.pdf", 40}, {"pequeno.pdf", 2}});
    sistema.esperarConcluidos(3);
    const FotoSistema foto = sistema.foto();
    const auto grande = acharTrabalho(foto.spooler.concluidos, "grande.pdf");
    const auto pequeno = acharTrabalho(foto.spooler.concluidos, "pequeno.pdf");
    v.verificar(grande && pequeno, "os dois foram concluídos");
    if (!grande || !pequeno) return;
    v.verificar(grande->impressora == "Rapida", "o 1º da fila (grande) foi para a mais rápida");
    v.verificar(pequeno->impressora == "Lenta", "o 2º da fila (pequeno) foi para a que sobrou");
    v.verificar(grande->inicio <= pequeno->inicio, "FIFO preservado: o pequeno NÃO foi despachado antes do grande");
    v.info("o pequeno TERMINOU em t=" + decimal(pequeno->fim) + "s e o grande em t=" + decimal(grande->fim) +
           "s: terminar antes não quebra FIFO, porque FIFO é a ordem de DESPACHO");
}

void adicionarImpressoraRodando(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Só a impressora A (1 pág/s); P1 envia 6 trabalhos de 4 páginas");
    sistema.adicionarImpressora("A", 1.0);
    sistema.criarProcesso("P1", criarLote("doc", 6, 4));
    sistema.relogio().dormir(3.0);

    v.passo("Com a simulação rodando, adiciona a impressora B (2 pág/s)");
    const int idB = sistema.adicionarImpressora("B", 2.0);
    v.verificar(idB > 0, "a impressora B foi registrada sem parar o sistema");
    v.verificar(sistema.esperarConcluidos(6), "os 6 trabalhos foram concluídos");
    const auto b = acharImpressora(sistema.foto(), idB);
    v.verificar(b && b->trabalhosConcluidos >= 1,
                "B entrou DISPONIVEL e já pegou trabalho da fila (" +
                    std::to_string(b ? b->trabalhosConcluidos : 0) + " concluído(s))");
}

void removerImpressoraLivre(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Impressoras A e B, ambas livres; remove B");
    sistema.adicionarImpressora("A", 2.0);
    const int idB = sistema.adicionarImpressora("B", 2.0);
    v.verificar(sistema.removerImpressora(idB), "remoção aceita (a thread de B terminou antes de o objeto ser destruído)");

    const FotoSistema foto = sistema.foto();
    v.verificar(foto.workers.front().impressoras.size() == 1 && !acharImpressora(foto, idB),
                "B saiu da lista; só A continua");
    v.verificar(foto.contagem(TipoEvento::TRABALHO_INTERROMPIDO) == 0, "nenhum trabalho foi interrompido");

    v.passo("O sistema continua funcionando com A");
    sistema.criarProcesso("P1", {{"depois.pdf", 4}});
    sistema.esperarConcluidos(1);
    const auto depois = acharTrabalho(sistema.foto().spooler.concluidos, "depois.pdf");
    v.verificar(depois && depois->impressora == "A", "o trabalho seguinte foi impresso normalmente pela A");
}

void removerImpressoraOcupada(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Impressora A (1 pág/s) começa a imprimir 'tese.pdf' (10 páginas)");
    const int idA = sistema.adicionarImpressora("A", 1.0);
    sistema.criarProcesso("P1", {{"tese.pdf", 10}});
    sistema.esperarImpressao(idA);
    sistema.relogio().dormir(4.5);

    v.passo("Remove A NO MEIO da impressão (remoção imediata = interrupção)");
    sistema.removerImpressora(idA);
    const auto t = acharTrabalho(sistema.foto().spooler.fila, "tese.pdf");
    v.verificar(t && t->estado == EstadoTrabalho::PRONTO, "o trabalho voltou para a fila como PRONTO");
    if (!t) return;
    const int restantes = t->paginasRestantes;
    v.verificar(t->interrupcoes == 1 && t->falhas == 0,
                "interrupção registrada, sem contar como falha (remoção é administrativa)");
    v.verificar(restantes > 0 && restantes < 10,
                "progresso preservado: A confirmou " + std::to_string(10 - restantes) + " páginas; faltam " +
                    std::to_string(restantes));

    v.passo("Adiciona a impressora B (2 pág/s) para continuar o trabalho");
    const int idB = sistema.adicionarImpressora("B", 2.0);
    sistema.esperarConcluidos(1);
    const FotoSistema foto = sistema.foto();
    const auto concluido = acharTrabalho(foto.spooler.concluidos, "tese.pdf");
    const auto b = acharImpressora(foto, idB);
    v.verificar(concluido && concluido->impressora == "B", "B concluiu o trabalho");
    v.verificar(b && b->paginasImpressas == restantes,
                "B imprimiu SÓ as " + std::to_string(restantes) + " páginas que faltavam");
    v.verificar(foto.paginasImpressas == 10, "total de páginas confirmadas = 10 (nada perdido, nada repetido)");
}

void semImpressoras(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Um worker ONLINE, mas SEM nenhuma impressora; P1 envia 5 trabalhos");
    sistema.adicionarWorker("worker-1");
    sistema.criarProcesso("P1", criarLote("espera", 5, 3));
    sistema.relogio().dormir(3.0);

    const FotoSpooler spooler = sistema.foto().spooler;
    v.verificar(spooler.fila.size() == 5 &&
                    std::all_of(spooler.fila.begin(), spooler.fila.end(),
                                [](const TrabalhoImpressao& t) { return t.estado == EstadoTrabalho::PRONTO; }),
                "os 5 trabalhos continuam na fila como PRONTO");
    v.verificar(spooler.concluidos.empty() && spooler.ocupacao == 5,
                "nenhum foi concluído e nenhum se perdeu (ocupação do spool = 5)");
    v.info("o Escalonador está DORMINDO na variável de condição (sem busy waiting) até surgir uma impressora");
}

void recuperacaoDaFila(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Sem impressoras; P1 envia 5 trabalhos, que ficam esperando");
    sistema.adicionarWorker("worker-1");
    sistema.criarProcesso("P1", criarLote("retomar", 5, 3));
    sistema.relogio().dormir(3.0);

    v.passo("Adiciona a impressora 'Nova' (4 pág/s): o escalonador acorda e a fila volta a andar");
    sistema.adicionarImpressora("Nova", 4.0);
    const bool terminou = sistema.esperarConcluidos(5);
    const FotoSpooler spooler = sistema.foto().spooler;
    v.verificar(terminou && spooler.fila.empty(), "os 5 trabalhos foram processados e a fila esvaziou");
    v.verificar(idsEmOrdem(spooler.concluidos), "foram atendidos na ordem de chegada (FIFO)");
}

void falhaDeWorker(Verificacao& v) {
    const Configuracao config = configuracaoDeTeste(20.0);
    SistemaDeTeste sistema(config);

    v.passo("worker-1 com A (1 pág/s) e worker-2 com B (1 pág/s); cada um imprime 12 páginas");
    v.info("heartbeat a cada " + segundos(config.intervaloHeartbeat) + "; DEGRADED após " +
           segundos(config.limiteDegradado) + " sem resposta; OFFLINE após " + segundos(config.timeoutOffline));
    const int worker1 = sistema.adicionarWorker("worker-1");
    const int worker2 = sistema.adicionarWorker("worker-2");
    const int idA = sistema.adicionarImpressora("A", 1.0, worker1);
    const int idB = sistema.adicionarImpressora("B", 1.0, worker2);
    sistema.criarProcesso("P1", {{"longo-1.pdf", 12}, {"longo-2.pdf", 12}});
    sistema.esperarImpressao(idA);
    sistema.esperarImpressao(idB);
    sistema.relogio().dormir(3.0);

    v.passo("Simula a queda do worker-1 (ele para de mandar heartbeat)");
    const auto chegouAoEstado = [&](EstadoWorker estado) {
        return esperarAte([&] {
            const auto worker = acharWorker(sistema.foto(), worker1);
            return worker && worker->estado == estado;
        });
    };
    sistema.simularFalhaDoWorker(worker1);
    const auto paginasDeA = [&] {
        const auto impressora = acharImpressora(sistema.foto(), idA);
        return impressora ? impressora->paginasImpressas : -1;
    };
    const int paginasAntes = paginasDeA();
    sistema.relogio().dormir(2.0);
    v.verificar(paginasDeA() == paginasAntes, "sem comunicação, a impressora A não confirmou nenhuma página");
    v.verificar(chegouAoEstado(EstadoWorker::OFFLINE), "o verificador de saúde detectou a queda: worker-1 OFFLINE");
    esperarAte([&] { return !sistema.foto().spooler.fila.empty(); });

    const FotoSistema foto = sistema.foto();
    const auto devolvido = acharTrabalho(foto.spooler.fila, "longo-1.pdf");
    const auto impressoraA = acharImpressora(foto, idA);
    v.verificar(foto.contagem(TipoEvento::WORKER_DEGRADADO) >= 1,
                "antes de OFFLINE ele passou por DEGRADED (a detecção usa timeout, não um único atraso)");
    v.verificar(devolvido && devolvido->falhas == 1 && devolvido->paginasRestantes < 12,
                "o trabalho do worker-1 voltou para a fila com o progresso confirmado (falhas = 1)");
    v.verificar(impressoraA && impressoraA->estado == EstadoImpressora::COM_FALHA, "a impressora A ficou COM_FALHA");

    v.passo("O worker-1 volta a responder");
    sistema.recuperarWorker(worker1);
    const bool voltou = chegouAoEstado(EstadoWorker::ONLINE);
    v.verificar(voltou && sistema.foto().contagem(TipoEvento::WORKER_RECUPERANDO) >= 1,
                "worker-1 passou por RECOVERING e voltou a ONLINE");
    v.verificar(sistema.esperarConcluidos(2), "os 2 trabalhos foram concluídos");
    v.verificar(sistema.foto().paginasImpressas == 24,
                "24 páginas confirmadas no total: nada perdido, nada repetido");
}

void rejeitarComSpoolCheio(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 5;
    config.esperaMaximaPorVaga = 0.0;
    SistemaDeTeste sistema(config);

    v.passo("Parte A: capacidade 5, política REJEITAR, sem impressoras; P1 tenta enviar 8 trabalhos");
    sistema.criarProcesso("P1", criarLote("lote", 8, 2));
    esperarAte([&] {
        const auto processo = acharProcesso(sistema.foto(), "P1");
        return processo && processo->estado == EstadoProcesso::ENCERRADO;
    });
    const FotoSistema foto = sistema.foto();
    const auto processo = acharProcesso(foto, "P1");
    v.verificar(foto.spooler.fila.size() == 5, "o spool aceitou só 5 trabalhos (a capacidade)");
    v.verificar(processo && processo->enviados == 5 && processo->rejeitados == 3,
                "nenhum trabalho sumiu: 5 aceitos + 3 rejeitados = 8");
    v.verificar(foto.contagem(TipoEvento::TRABALHO_REJEITADO) == 3, "as 3 rejeições viraram eventos e métrica");
}

void esperarComSpoolCheio(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 3;
    SistemaDeTeste sistema(config);

    v.passo("Parte B: capacidade 3, política ESPERAR, 1 impressora (4 pág/s); P1 envia 8 trabalhos rápido");
    sistema.adicionarImpressora("A", 4.0);
    sistema.criarProcesso("P1", criarLote("rajada", 8, 4));
    const bool terminou = sistema.esperarConcluidos(8);
    const FotoSistema foto = sistema.foto();
    v.verificar(terminou && foto.contagem(TipoEvento::TRABALHO_REJEITADO) == 0,
                "os 8 foram aceitos e concluídos: o produtor ESPEROU vaga em vez de ser rejeitado");
    v.verificar(foto.spooler.picoDeOcupacao == 3, "o spool encheu, mas nunca passou da capacidade (pico = 3)");
    v.verificar(foto.contagem(TipoEvento::FILA_CHEIA) >= 1,
                "o produtor foi freado " + std::to_string(foto.contagem(TipoEvento::FILA_CHEIA)) +
                    " vez(es) pelo semáforo 'vagas' (backpressure)");
}

void sobrecarga(Verificacao& v) {
    rejeitarComSpoolCheio(v);
    esperarComSpoolCheio(v);
}

void deadLetterQueue(Verificacao& v) {
    SistemaDeTeste sistema(configuracaoDeTeste(20.0));

    v.passo("Impressora 'Instavel' (2 pág/s); P1 envia 'contrato.pdf' (40 pág); limite de falhas = 3");
    const int id = sistema.adicionarImpressora("Instavel", 2.0);
    sistema.criarProcesso("P1", {{"contrato.pdf", 40}});
    for (int tentativa = 1; tentativa <= 3; tentativa++) {
        v.passo("Tentativa " + std::to_string(tentativa) + ": imprime ~1,5 s e sofre um atolamento de papel");
        sistema.repararImpressora(id);
        sistema.esperarImpressao(id);
        sistema.relogio().dormir(1.5);
        sistema.falharImpressora(id);
        esperarAte([&] { return sistema.foto().contagem(TipoEvento::TRABALHO_INTERROMPIDO) == tentativa; });
        if (tentativa == 3) continue;
        esperarAte([&] { return !sistema.foto().spooler.fila.empty(); });
        const auto t = acharTrabalho(sistema.foto().spooler.fila, "contrato.pdf");
        v.verificar(t && t->falhas == tentativa,
                    "voltou para a fila com falhas = " + std::to_string(tentativa) + " (abaixo do limite)");
    }

    esperarAte([&] { return !sistema.foto().spooler.dlq.empty(); });
    const FotoSpooler spooler = sistema.foto().spooler;
    const auto t = acharTrabalho(spooler.dlq, "contrato.pdf");
    v.verificar(t && t->estado == EstadoTrabalho::FALHOU && t->falhas == 3,
                "na 3ª falha o trabalho foi para a DLQ (estado FALHOU)");
    if (!t) return;
    v.verificar(!t->motivoDaFalha.empty(), "o motivo ficou registrado: " + t->motivoDaFalha);
    v.verificar(t->paginasImpressas() > 0, "progresso preservado na DLQ: " + std::to_string(t->paginasImpressas()) +
                                               "/40 páginas confirmadas");
    v.verificar(spooler.ocupacao == 0 && spooler.fila.empty(), "a vaga do spool foi liberada e a fila ficou vazia");

    v.passo("Repara a impressora e reenvia MANUALMENTE o trabalho da DLQ");
    sistema.repararImpressora(id);
    std::string erro;
    v.verificar(sistema.reenviarDaDLQ(t->id, erro), "reenvio manual aceito");
    const bool terminou = sistema.esperarConcluidos(1);
    const FotoSistema foto = sistema.foto();
    v.verificar(terminou && foto.spooler.dlq.empty(), "o trabalho reenviado foi concluído e a DLQ esvaziou");
    v.verificar(foto.paginasImpressas == 40, "total de páginas confirmadas = 40 (as já impressas não se repetiram)");
}

void concorrencia(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(5.0);
    config.capacidadeDoSpool = 200;
    SistemaDeTeste sistema(config, false);

    v.passo("8 processos x 10 trabalhos (sementes fixas) e 4 impressoras em 2 workers, tudo ao mesmo tempo");
    const int worker1 = sistema.adicionarWorker("worker-1");
    const int worker2 = sistema.adicionarWorker("worker-2");
    sistema.adicionarImpressora("A1", 1.0, worker1);
    const int idA2 = sistema.adicionarImpressora("A2", 2.0, worker1);
    const int idB1 = sistema.adicionarImpressora("B1", 3.0, worker2);
    sistema.adicionarImpressora("B2", 4.0, worker2);

    std::mt19937 gerador(2026);
    std::uniform_int_distribution<int> sorteioDePaginas(1, 6);
    std::uniform_real_distribution<double> sorteioDeIntervalo(0.0, 0.5);
    int somaDePaginas = 0;
    for (int p = 1; p <= 8; p++) {
        std::vector<PedidoDeImpressao> pedidos = criarLote("p" + std::to_string(p), 10, 1);
        for (PedidoDeImpressao& pedido : pedidos) {
            pedido.paginas = sorteioDePaginas(gerador);
            pedido.intervaloAntes = sorteioDeIntervalo(gerador);
            somaDePaginas += pedido.paginas;
        }
        sistema.criarProcesso("P" + std::to_string(p), pedidos);
    }

    v.passo("Caos durante a execução: adiciona 'Extra', remove A2 (imediata), falha e repara B1");
    sistema.relogio().dormir(3.0);
    sistema.adicionarImpressora("Extra", 5.0, worker2);
    sistema.relogio().dormir(2.0);
    sistema.removerImpressora(idA2);
    sistema.relogio().dormir(2.0);
    sistema.falharImpressora(idB1);
    sistema.relogio().dormir(1.0);
    sistema.repararImpressora(idB1);

    v.verificar(sistema.esperarConcluidos(80), "80/80 concluídos antes do limite de tempo: nenhum travamento (deadlock)");
    const FotoSistema foto = sistema.foto();
    std::set<int> ids;
    for (const TrabalhoImpressao& t : foto.spooler.concluidos) ids.insert(t.id);
    v.verificar(ids.size() == 80, "nenhum trabalho concluído duas vezes (80 ids únicos)");
    v.verificar(foto.paginasImpressas == somaDePaginas,
                "páginas confirmadas = soma das páginas pedidas (" + std::to_string(somaDePaginas) +
                    "): nada perdido, nada repetido");
    v.verificar(foto.spooler.fila.empty() && foto.spooler.ocupacao == 0 && foto.spooler.dlq.empty(),
                "fila e spool vazios no final");
    v.info("interrupções durante o caos: " + std::to_string(foto.contagem(TipoEvento::TRABALHO_INTERROMPIDO)) +
           " · threads envolvidas: 8 processos + 5 impressoras + escalonador + verificador de saúde");
}

void encerramentoSeguro(Verificacao& v) {
    Configuracao config = configuracaoDeTeste(20.0);
    config.capacidadeDoSpool = 3;
    config.esperaMaximaPorVaga = 1000.0;
    SistemaDeTeste sistema(config);

    v.passo("Monta threads BLOQUEADAS de vários jeitos ao mesmo tempo:");
    v.info("P1 preso no semáforo 'vagas' (spool cheio) · P2 dormindo entre envios · A imprimindo");
    v.info("B COM_FALHA · escalonador esperando impressora livre · verificador de saúde dormindo");
    const int idA = sistema.adicionarImpressora("A", 1.0);
    const int idB = sistema.adicionarImpressora("B", 1.0);
    sistema.falharImpressora(idB);
    sistema.criarProcesso("P1", criarLote("enorme", 10, 50));
    sistema.criarProcesso("P2", {{"depois.pdf", 5, 1000.0}});
    sistema.esperarImpressao(idA);
    esperarAte([&] { return sistema.foto().spooler.ocupacao == 3; });
    sistema.relogio().dormir(2.0);

    v.passo("Chama encerrar() e mede quanto tempo leva");
    const double ms = sistema.medirEncerramento();
    v.verificar(ms < 3000.0, "encerrar() terminou em " + decimal(ms, 0) +
                                 " ms: todas as threads acordaram e fizeram join (nenhuma presa)");

    const FotoSistema foto = sistema.foto();
    const FotoSpooler& spooler = foto.spooler;
    const auto p1 = acharProcesso(foto, "P1");
    const auto p2 = acharProcesso(foto, "P2");
    v.verificar(p1 && p1->estado == EstadoProcesso::ENCERRADO, "P1 (preso esperando vaga) foi liberado");
    v.verificar(p2 && p2->estado == EstadoProcesso::ENCERRADO, "P2 (dormindo entre envios) foi liberado");
    v.verificar(foto.contagem(TipoEvento::TRABALHO_RECEBIDO) == 3 && spooler.fila.size() == 3,
                "nenhum trabalho aceito se perdeu: 3 aceitos = 3 na fila");
    v.verificar(std::any_of(spooler.fila.begin(), spooler.fila.end(),
                            [](const TrabalhoImpressao& t) { return t.interrupcoes == 1 && t.paginasRestantes < 50; }),
                "o trabalho que estava imprimindo voltou para a fila com o progresso");
}

struct CasoDoCheckpoint {
    std::string nome;
    std::vector<ImpressoraSimulada> impressoras;
    std::vector<std::string> distribuicao;
    ResumoDeTempos esperado;
};

const std::vector<EntradaDeTrabalho> ENTRADAS_DO_CHECKPOINT = {
    {"J1", 30, 0.0}, {"J2", 2, 0.0}, {"J3", 60, 0.0}, {"J4", 4, 0.0}, {"J5", 12, 0.0}};

const std::vector<CasoDoCheckpoint> CASOS_DO_CHECKPOINT = {
    {"Cenário A: impressora A (2 pág/s)", {{"A", 2.0}}, {"A", "A", "A", "A", "A"}, {5, 25.0, 35.8, 54.0}},
    {"Cenário B: A (2 pág/s) e B (1 pág/s)", {{"A", 2.0}, {"B", 1.0}}, {"A", "B", "B", "A", "A"}, {5, 6.8, 23.8, 62.0}},
};

void compararComCheckpoint(Verificacao& v, std::vector<TrabalhoImpressao> trabalhos, const CasoDoCheckpoint& caso,
                           double toleranciaNasMedias, double toleranciaNoTotal) {
    std::sort(trabalhos.begin(), trabalhos.end(),
              [](const TrabalhoImpressao& a, const TrabalhoImpressao& b) { return a.id < b.id; });
    const ResumoDeTempos resumo = calcularResumo(trabalhos);
    imprimirTabela(trabalhos, resumo);

    std::vector<std::string> distribuicao;
    for (const TrabalhoImpressao& t : trabalhos) distribuicao.push_back(t.impressora);
    const auto comparar = [&](const std::string& nome, double medido, double esperado, double tolerancia) {
        v.verificar(proximo(medido, esperado, tolerancia),
                    nome + ": " + decimal(medido, 2) + " s (checkpoint: " + decimal(esperado) + " s, diferença " +
                        decimal(std::fabs(medido - esperado), 2) + " s)");
    };
    v.verificar(distribuicao == caso.distribuicao, "cada trabalho foi para a impressora prevista no checkpoint");
    comparar("espera média", resumo.esperaMedia, caso.esperado.esperaMedia, toleranciaNasMedias);
    comparar("retorno médio", resumo.retornoMedio, caso.esperado.retornoMedio, toleranciaNasMedias);
    comparar("tempo total", resumo.tempoTotal, caso.esperado.tempoTotal, toleranciaNoTotal);
}

void checkpointDeterministico(Verificacao& v) {
    v.info("Simulação de eventos discretos: o relógio salta de evento em evento, sem threads.");
    v.info("Usa as MESMAS regras do Escalonador (FIFO + impressora mais rápida) e as mesmas fórmulas.");
    for (const CasoDoCheckpoint& caso : CASOS_DO_CHECKPOINT) {
        v.passo(caso.nome + " · FIFO · os 5 trabalhos chegam juntos em t = 0");
        const ResultadoDaSimulacao fifo =
            simularDeterministico(ENTRADAS_DO_CHECKPOINT, caso.impressoras, PoliticaEscalonamento::FIFO);
        compararComCheckpoint(v, fifo.trabalhos, caso, 1e-9, 1e-9);

        const ResultadoDaSimulacao sjf =
            simularDeterministico(ENTRADAS_DO_CHECKPOINT, caso.impressoras, PoliticaEscalonamento::SJF_EXPERIMENTAL);
        v.info("só para comparar, com SJF: espera média " + segundos(sjf.resumo.esperaMedia) + ", retorno médio " +
               segundos(sjf.resumo.retornoMedio) + ", tempo total " + segundos(sjf.resumo.tempoTotal));
    }
    v.info("SJF reduz a espera média, mas um trabalho grande pode esperar para sempre se sempre chegarem");
    v.info("trabalhos pequenos (starvation). Por isso o checkpoint usa FIFO.");
}

void checkpointComThreads(Verificacao& v) {
    v.info("Agora com o sistema de verdade: threads, semáforos e relógio acelerado (1 s = 50 ms).");
    v.info("Tolerância: ±1 s nas médias e ±2 s no total (o SO acorda cada thread um pouco depois do prazo).");
    for (const CasoDoCheckpoint& caso : CASOS_DO_CHECKPOINT) {
        v.passo(caso.nome + " · threads reais");
        SistemaDeTeste sistema(configuracaoDeTeste(50.0));
        for (const ImpressoraSimulada& impressora : caso.impressoras) {
            sistema.adicionarImpressora(impressora.nome, impressora.velocidade);
        }
        std::vector<PedidoDeImpressao> pedidos;
        for (const EntradaDeTrabalho& entrada : ENTRADAS_DO_CHECKPOINT) {
            pedidos.push_back({entrada.arquivo, entrada.paginas});
        }
        sistema.criarProcesso("Checkpoint", pedidos);
        v.verificar(sistema.esperarConcluidos(5), "os 5 trabalhos foram concluídos");
        compararComCheckpoint(v, sistema.foto().spooler.concluidos, caso, 1.0, 2.0);
    }
    v.info("O cenário 15 prova as regras com números exatos; este prova que as threads seguem as regras.");
}
}

std::vector<Cenario> cenariosBasicos() {
    return {
        {1, "Impressão normal", "ciclo PRONTO/IMPRIMINDO/CONCLUIDO, relógio simulado", impressaoNormal},
        {2, "Múltiplos processos", "threads produtoras, exclusão mútua na fila, FIFO", multiplosProcessos},
        {3, "Múltiplas impressoras", "fila única compartilhada, consumidores concorrentes", multiplasImpressoras},
        {4, "Impressora mais rápida", "regra de escolha da impressora sem quebrar FIFO", impressoraMaisRapida},
        {5, "Adicionar impressora rodando", "gerenciamento dinâmico, variável de condição", adicionarImpressoraRodando},
        {6, "Remover impressora livre", "ciclo de vida de thread (join antes de destruir)", removerImpressoraLivre},
        {7, "Remover impressora ocupada", "interrupção, volta a PRONTO, checkpoint por página", removerImpressoraOcupada},
        {8, "Todas as impressoras indisponíveis", "trabalhos esperam sem perda, sem busy waiting", semImpressoras},
        {9, "Recuperação da fila", "o escalonador acorda quando surge impressora", recuperacaoDaFila},
        {10, "Falha de worker", "heartbeat, timeout, DEGRADED/OFFLINE/RECOVERING", falhaDeWorker},
        {11, "Sobrecarga", "backpressure com o semáforo 'vagas' (rejeitar x esperar)", sobrecarga},
        {12, "Dead Letter Queue", "limite de falhas, DLQ, reenvio manual", deadLetterQueue},
        {13, "Concorrência (estresse)", "muitos produtores e consumidores, ausência de deadlock", concorrencia},
        {14, "Encerramento seguro", "acordar threads bloqueadas e fazer join", encerramentoSeguro},
        {15, "Checkpoint (determinístico)", "FIFO, espera/retorno/tempo total exatos", checkpointDeterministico},
        {16, "Checkpoint (threads reais)", "a implementação concorrente segue as regras", checkpointComThreads},
    };
}
}
