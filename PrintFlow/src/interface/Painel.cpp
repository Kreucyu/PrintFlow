// =====================================================================================================
// ARQUIVO: Painel.cpp  (desenho da CLI)
//
// Só apresentação. O único ponto de concorrência é "mutexSaida": o log ao vivo é escrito por QUALQUER
// thread do simulador (pelo ouvinte do Monitoramento), então a escrita no console é protegida por um mutex
// para as linhas não se misturarem. [SO: DEADLOCK] Essa trava é a ÚLTIMA na ordem global das travas
// ("saída do terminal"): quem a segura não chama mais nada do sistema.
// =====================================================================================================
#include "interface/Painel.hpp"

#include <algorithm>
#include <iostream>
#include <mutex>

#include "nucleo/Formatacao.hpp"

namespace painel {
namespace {
bool coresLigadas = true;
std::mutex mutexSaida;          // [SO: MUTEX] protege o console (std::cout) no log ao vivo
const size_t LARGURA = 96;      // largura do painel em colunas

// Repete um pedaço de texto (ex.: repetir("─", 10)).
std::string repetir(const std::string& pedaco, size_t vezes) {
    std::string resultado;
    for (size_t i = 0; i < vezes; i++) resultado += pedaco;
    return resultado;
}

// Quantas COLUNAS o texto ocupa na tela. Não é o mesmo que texto.size(), porque:
//   - os códigos de cor ("\x1b[...m") não aparecem na tela;
//   - em UTF-8, letras acentuadas e símbolos (á, █, ─) ocupam 2 ou 3 bytes, mas só 1 coluna.
//     Os bytes de "continuação" do UTF-8 têm o formato 10xxxxxx, por isso "(c & 0xC0) != 0x80" conta só
//     o primeiro byte de cada caractere.
size_t larguraVisivel(const std::string& texto) {
    size_t largura = 0;
    for (size_t i = 0; i < texto.size(); i++) {
        unsigned char c = static_cast<unsigned char>(texto[i]);
        if (c == 0x1b) {
            while (i < texto.size() && texto[i] != 'm') i++;   // pula o código de cor inteiro
            continue;
        }
        if ((c & 0xC0) != 0x80) largura++;
    }
    return largura;
}

// Barra de progresso, ex.: ██████░░░░ para 60%.
std::string barra(double fracao, int largura) {
    fracao = std::max(0.0, std::min(1.0, fracao));
    int cheios = static_cast<int>(fracao * largura + 0.5);
    return cor(cores::CIANO, repetir("█", static_cast<size_t>(cheios))) +
           cor(cores::CINZA, repetir("░", static_cast<size_t>(largura - cheios)));
}

// "Rótulo ........ valor" com pontinhos até a largura.
std::string chaveValor(const std::string& rotulo, const std::string& valor, size_t largura) {
    size_t usados = larguraVisivel(rotulo) + larguraVisivel(valor) + 2;
    std::string pontos = usados < largura ? std::string(largura - usados, '.') : "";
    return rotulo + " " + cor(cores::CINZA, pontos) + " " + valor;
}

// [C++] SOBRECARGA: mesmo nome, parâmetros diferentes (como em Java/C#). Esta aceita um número.
std::string chaveValor(const std::string& rotulo, long long valor, size_t largura) {
    return chaveValor(rotulo, std::to_string(valor), largura);
}

void avisar(std::ostream& saida, const std::string& texto) {
    saida << cor(cores::CINZA, "   " + texto) << '\n';
}

std::string porcentagem(double fracao) {
    return std::to_string(static_cast<int>(fracao * 100.0 + 0.5)) + "%";
}

// Cores por estado (as mesmas ideias de cor da GUI).
const char* corDoWorker(EstadoWorker estado) {
    switch (estado) {
        case EstadoWorker::ONLINE:     return cores::VERDE;
        case EstadoWorker::DEGRADED:   return cores::AMARELO;
        case EstadoWorker::OFFLINE:    return cores::VERMELHO;
        case EstadoWorker::RECOVERING: return cores::CIANO;
    }
    return cores::RESET;
}

const char* corDaImpressora(EstadoImpressora estado) {
    switch (estado) {
        case EstadoImpressora::DISPONIVEL: return cores::VERDE;
        case EstadoImpressora::IMPRIMINDO: return cores::CIANO;
        case EstadoImpressora::COM_FALHA:  return cores::VERMELHO;
        case EstadoImpressora::ENCERRANDO: return cores::AMARELO;
    }
    return cores::RESET;
}

// Cor de cada tipo de evento: verde = deu certo, amarelo = atenção, vermelho = falha...
const char* corDoEvento(TipoEvento tipo) {
    switch (tipo) {
        case TipoEvento::TRABALHO_CONCLUIDO:
        case TipoEvento::WORKER_RECUPERADO:
        case TipoEvento::WORKER_NORMALIZADO:
        case TipoEvento::IMPRESSORA_REPARADA:
            return cores::VERDE;
        case TipoEvento::TRABALHO_RECEBIDO:
        case TipoEvento::TRABALHO_INICIADO:
        case TipoEvento::TRABALHO_REENVIADO:
            return cores::CIANO;
        case TipoEvento::FILA_CHEIA:
        case TipoEvento::TRABALHO_INTERROMPIDO:
        case TipoEvento::TRABALHO_DEVOLVIDO:
        case TipoEvento::WORKER_DEGRADADO:
        case TipoEvento::WORKER_RECUPERANDO:
            return cores::AMARELO;
        case TipoEvento::TRABALHO_REJEITADO:
        case TipoEvento::TRABALHO_NA_DLQ:
        case TipoEvento::IMPRESSORA_COM_FALHA:
        case TipoEvento::WORKER_OFFLINE:
        case TipoEvento::WORKER_FALHA_SIMULADA:
            return cores::VERMELHO;
        case TipoEvento::IMPRESSORA_ADICIONADA:
        case TipoEvento::IMPRESSORA_REMOVIDA:
            return cores::AZUL;
        case TipoEvento::WORKER_ADICIONADO:
        case TipoEvento::WORKER_REMOVIDO:
        case TipoEvento::WORKER_VOLTOU_A_RESPONDER:
            return cores::MAGENTA;
        case TipoEvento::PROCESSO_CRIADO:
        case TipoEvento::PROCESSO_ENCERRADO:
            return cores::CINZA;
        case TipoEvento::SISTEMA:
            return cores::NEGRITO;
    }
    return cores::RESET;
}
}

void ativarCores(bool ativas) { coresLigadas = ativas; }

// Envolve o texto com o código da cor e o RESET no fim (ou devolve o texto puro, se as cores estão desligadas).
std::string cor(const char* codigo, const std::string& texto) {
    if (!coresLigadas) return texto;
    return std::string(codigo) + texto + cores::RESET;
}

// Ajusta o texto à largura: completa com espaços ou corta e põe "…" (sem quebrar códigos de cor nem
// caracteres UTF-8 no meio).
std::string ajustar(const std::string& texto, size_t largura, bool alinharADireita) {
    size_t atual = larguraVisivel(texto);
    if (atual <= largura) {
        std::string espacos(largura - atual, ' ');
        return alinharADireita ? espacos + texto : texto + espacos;
    }
    if (largura == 0) return "";

    std::string resultado;
    size_t contados = 0;
    bool temCor = false;
    for (size_t i = 0; i < texto.size(); i++) {
        unsigned char c = static_cast<unsigned char>(texto[i]);
        if (c == 0x1b) {
            // Copia o código de cor inteiro (não conta como coluna).
            size_t fim = texto.find('m', i);
            if (fim == std::string::npos) break;   // [C++] npos = "não encontrado" (≈ -1 do indexOf)
            resultado += texto.substr(i, fim - i + 1);
            temCor = true;
            i = fim;
            continue;
        }
        if ((c & 0xC0) != 0x80) {
            if (contados + 1 >= largura) break;   // deixa 1 coluna para o "…"
            contados++;
        }
        resultado += static_cast<char>(c);
    }
    resultado += "…";
    if (temCor && coresLigadas) resultado += cores::RESET;
    return resultado;
}

// Escreve uma linha inteira de uma vez, com exclusão mútua.
void imprimirLinha(const std::string& linha) {
    // [SO: MUTEX] Região crítica: o console. Sem a trava, duas threads poderiam intercalar letras na tela.
    std::lock_guard<std::mutex> trava(mutexSaida);
    std::cout << linha << '\n' << std::flush;
}

// "14:30:05 t=  12,5s  TRABALHO_CONCLUIDO   J3   'tese.pdf' concluído..."
std::string formatarEvento(const Evento& evento) {
    // Pega só a hora "HH:MM:SS" de "AAAA-MM-DD HH:MM:SS.mmm" (substr(11, 8) ≈ substring(11, 19)).
    std::string hora = evento.dataHora.size() >= 19 ? evento.dataHora.substr(11, 8) : evento.dataHora;
    return cor(cores::CINZA, hora + " t=" + ajustar(decimal(evento.tempoSimulado), 6, true) + "s") + "  " +
           cor(corDoEvento(evento.tipo), ajustar(nomeDoTipo(evento.tipo), 25)) + " " +
           ajustar(evento.origem, 16) + " " + evento.mensagem;
}

// Limpa a tela: "\x1b[2J" apaga tudo e "\x1b[H" leva o cursor para o canto. Sem cores: só pula linhas.
void limparTela(std::ostream& saida) {
    if (coresLigadas) saida << "\x1b[2J\x1b[H";
    else saida << std::string(3, '\n');
}

void titulo(std::ostream& saida, const std::string& texto) {
    saida << '\n' << cor(cores::NEGRITO, " " + texto) << '\n'
          << cor(cores::CINZA, " " + repetir("─", LARGURA - 2)) << '\n';
}

// -----------------------------------------------------------------------------------------------------
// desenharPainel: o comando "painel" (e cada quadro do "monitor").
// -----------------------------------------------------------------------------------------------------
void desenharPainel(std::ostream& saida, const FotoSistema& foto, const Metricas& m) {
    // Moldura do cabeçalho.
    std::string esquerda = " PRINTFLOW · painel de monitoramento";
    std::string direita = "t = " + decimal(foto.agora) + " s simulados · 1 s = " +
                          decimal(foto.msReaisPorSegundo, 0) + " ms · " + nomeDaPolitica(foto.politica) + " ";
    size_t interno = LARGURA - 2;
    saida << cor(cores::AZUL, "╭" + repetir("─", interno) + "╮") << '\n';
    saida << cor(cores::AZUL, "│") << cor(cores::NEGRITO, ajustar(esquerda, interno - larguraVisivel(direita)))
          << direita << cor(cores::AZUL, "│") << '\n';
    saida << cor(cores::AZUL, "╰" + repetir("─", interno) + "╯") << '\n';

    // Linha da saúde geral (mesma regra da GUI: calcularMetricas).
    std::string saude;
    if (m.saude == SaudeGeral::OFFLINE) {
        saude = cor(cores::VERMELHO, "● SEM IMPRESSORAS UTILIZÁVEIS") + cor(cores::CINZA, " (trabalhos aguardam na fila)");
    } else if (m.saude == SaudeGeral::DEGRADADO) {
        saude = cor(cores::AMARELO, "● DEGRADADO");
    } else {
        saude = cor(cores::VERDE, "● OPERANDO");
    }
    saida << " Saúde: " << saude << "   Workers " << m.workersOnline << "/" << m.workersTotal << " online"
          << "   Impressoras: " << m.impressorasLivres << " livre(s) · " << m.impressorasOcupadas
          << " imprimindo · " << m.impressorasComFalha << " com falha";
    if (!foto.monitoramentoAtivo) saida << cor(cores::VERMELHO, "   [MONITORAMENTO DESLIGADO]");
    saida << "\n\n";

    // Três colunas lado a lado: TRABALHOS | SPOOL | DESEMPENHO (cada uma é uma lista de 7 linhas).
    const size_t coluna = 30;
    std::vector<std::string> trabalhos = {
        cor(cores::NEGRITO, "TRABALHOS"),
        chaveValor("Recebidos", m.recebidos, coluna),
        chaveValor("Concluídos", cor(cores::VERDE, std::to_string(m.concluidos)), coluna),
        chaveValor("Em impressão", m.emExecucao, coluna),
        chaveValor("Rejeitados", m.rejeitados, coluna),
        chaveValor("Na DLQ", m.naDLQ > 0 ? cor(cores::VERMELHO, std::to_string(m.naDLQ)) : "0", coluna),
        chaveValor("Interrupções", m.interrupcoes, coluna),
    };
    // [SO: SEMÁFORO] Ocupação do spool = pendentes / capacidade (o quanto do semáforo "vagas" está em uso).
    double ocupacao = m.capacidade > 0 ? static_cast<double>(m.pendentes) / m.capacidade : 0.0;
    std::vector<std::string> spool = {
        cor(cores::NEGRITO, "SPOOL"),
        chaveValor("Na fila (PRONTO)", m.tamanhoDaFila, coluna),
        chaveValor("Pendentes", std::to_string(m.pendentes) + "/" + std::to_string(m.capacidade), coluna),
        "Ocupação " + barra(ocupacao, 16) + " " + porcentagem(ocupacao),
        chaveValor("Pico da fila", m.picoDaFila, coluna),
        chaveValor("Devolvidos à fila", m.devolvidos, coluna),
        chaveValor("Reenviados (DLQ)", m.reenviados, coluna),
    };
    std::vector<std::string> desempenho = {
        cor(cores::NEGRITO, "DESEMPENHO"),
        chaveValor("Espera média", segundos(m.tempos.esperaMedia), coluna),
        chaveValor("Retorno médio", segundos(m.tempos.retornoMedio), coluna),
        chaveValor("Tempo total", segundos(m.tempos.tempoTotal), coluna),
        chaveValor("Throughput", decimal(m.throughputPorMinuto) + " trab/min", coluna),
        chaveValor("Páginas impressas", m.paginasImpressas, coluna),
        chaveValor("Utilização média", porcentagem(m.utilizacaoMedia), coluna),
    };
    for (size_t i = 0; i < trabalhos.size(); i++) {
        saida << ' ' << ajustar(trabalhos[i], coluna) << "  " << ajustar(spool[i], coluna) << "  "
              << desempenho[i] << '\n';
    }

    desenharWorkersEImpressoras(saida, foto);
    desenharFila(saida, foto, 6);   // só os 6 primeiros da fila
    titulo(saida, "EVENTOS RECENTES");
    desenharEventos(saida, foto.eventos, true);
}

// Comando "impressoras": cada worker com as suas impressoras, estado, trabalho atual e progresso.
void desenharWorkersEImpressoras(std::ostream& saida, const FotoSistema& foto) {
    titulo(saida, "WORKERS E IMPRESSORAS");
    if (foto.workers.empty()) {
        avisar(saida, "(nenhum worker; use add-worker ou add-impressora)");
        return;
    }
    for (const FotoWorker& worker : foto.workers) {
        saida << ' ' << cor(corDoWorker(worker.estado), "●") << ' '
              << ajustar("#" + std::to_string(worker.id) + " " + worker.nome, 14) << ' '
              << cor(corDoWorker(worker.estado), ajustar(nomeDoEstado(worker.estado), 11))
              << cor(cores::CINZA, "heartbeat há " + segundos(worker.atrasoDoHeartbeat) + " · capacidade " +
                                       decimal(worker.capacidade) + " pág/s · " +
                                       std::to_string(worker.trabalhosAtivos) + " ativo(s)");
        if (worker.falhaSimulada) saida << cor(cores::VERMELHO, "  [falha simulada]");
        saida << '\n';
        if (worker.impressoras.empty()) {
            saida << cor(cores::CINZA, "      (sem impressoras)") << '\n';
            continue;
        }
        for (const FotoImpressora& impressora : worker.impressoras) {
            std::string trabalho;
            std::string progresso;
            if (impressora.trabalho.has_value()) {
                // [C++] "*impressora.trabalho" = o trabalho dentro do optional; "const X& t" = apelido sem cópia.
                const TrabalhoImpressao& t = *impressora.trabalho;
                trabalho = nomeDoTrabalho(t.id) + " " + t.nomeArquivo;
                double fracao = t.totalPaginas > 0 ? static_cast<double>(t.paginasImpressas()) / t.totalPaginas : 0.0;
                progresso = barra(fracao, 10) + " " +
                            ajustar(std::to_string(t.paginasImpressas()) + "/" + std::to_string(t.totalPaginas), 7, true);
            } else {
                progresso = std::string(18, ' ');
            }
            saida << "    " << ajustar("#" + std::to_string(impressora.id), 4) << ajustar(impressora.nome, 13)
                  << ajustar(decimal(impressora.velocidade) + " pág/s", 11, true) << "  "
                  << cor(corDaImpressora(impressora.estado), ajustar(nomeDoEstado(impressora.estado), 11)) << ' '
                  << ajustar(trabalho, 22) << ' ' << progresso << "  uso "
                  << ajustar(porcentagem(impressora.utilizacao), 4, true);
            if (!impressora.comunicacaoOk) saida << cor(cores::VERMELHO, " sem comunicação");
            saida << '\n';
        }
    }
}

// Comando "fila": os trabalhos PRONTO na ordem do spool (o primeiro é o próximo a sair, FIFO).
void desenharFila(std::ostream& saida, const FotoSistema& foto, size_t maximo) {
    const FotoSpooler& spooler = foto.spooler;
    titulo(saida, "FILA DO SPOOL  (" + std::to_string(spooler.fila.size()) +
                      " pronto(s) · mais antigo primeiro · ocupação " + std::to_string(spooler.ocupacao) + "/" +
                      std::to_string(spooler.capacidade) + ")");
    if (spooler.fila.empty()) {
        avisar(saida, "(vazia)");
        return;
    }
    size_t mostrados = std::min(maximo, spooler.fila.size());
    for (size_t i = 0; i < mostrados; i++) {
        const TrabalhoImpressao& t = spooler.fila[i];
        std::string detalhe = "esperando " + segundos(foto.agora - t.entrouNaFilaEm);
        // Trabalho que já foi interrompido: mostra em amarelo quantas páginas faltam (checkpoint por página).
        if (t.interrupcoes > 0) {
            detalhe += cor(cores::AMARELO, "  retomado: faltam " + std::to_string(t.paginasRestantes) + "/" +
                                               std::to_string(t.totalPaginas) + " (" +
                                               std::to_string(t.interrupcoes) + " interrupção(ões))");
        }
        saida << "   " << ajustar(std::to_string(i + 1) + "º", 4) << ajustar(nomeDoTrabalho(t.id), 6)
              << ajustar(t.nomeArquivo, 20) << ajustar(std::to_string(t.paginasRestantes) + " pág", 8, true)
              << "  de " << ajustar(t.nomeProcesso, 12) << detalhe << '\n';
    }
    if (spooler.fila.size() > mostrados) {
        saida << cor(cores::CINZA, "   ... e mais " + std::to_string(spooler.fila.size() - mostrados) +
                                       " (comando 'fila' mostra todos)")
              << '\n';
    }
}

// Comando "processos": os produtores e quantos envios cada um fez.
void desenharProcessos(std::ostream& saida, const FotoSistema& foto) {
    titulo(saida, "PROCESSOS (clientes / produtores)");
    if (foto.processos.empty()) {
        avisar(saida, "(nenhum processo criado)");
        return;
    }
    saida << cor(cores::CINZA, "   id   nome          estado       enviados  rejeitados") << '\n';
    for (const FotoProcesso& p : foto.processos) {
        const char* c = p.estado == EstadoProcesso::ENCERRADO ? cores::CINZA : cores::VERDE;
        saida << "   " << ajustar(std::to_string(p.id), 5) << ajustar(p.nome, 14)
              << cor(c, ajustar(nomeDoEstado(p.estado), 12))
              << ajustar(std::to_string(p.enviados) + "/" + std::to_string(p.pedidos), 9, true)
              << ajustar(std::to_string(p.rejeitados), 12, true) << '\n';
    }
}

// Comando "dlq": trabalhos que falharam vezes demais, com o motivo e como reenviar.
void desenharDLQ(std::ostream& saida, const FotoSistema& foto) {
    titulo(saida, "DEAD LETTER QUEUE (trabalhos que falharam demais)");
    if (foto.spooler.dlq.empty()) {
        avisar(saida, "(vazia)");
        return;
    }
    for (const TrabalhoImpressao& t : foto.spooler.dlq) {
        saida << "   " << cor(cores::VERMELHO, ajustar(nomeDoTrabalho(t.id), 6)) << ajustar(t.nomeArquivo, 20)
              << "faltam " << t.paginasRestantes << "/" << t.totalPaginas << " pág · " << t.falhas << " falha(s)\n"
              << cor(cores::CINZA, "         motivo: " + t.motivoDaFalha) << '\n';
    }
    saida << cor(cores::CINZA, "   use: reenviar <idTrabalho>  (ex.: reenviar " +
                                   std::to_string(foto.spooler.dlq.front().id) + ")")
          << '\n';
}

// Lista de eventos (cortando as linhas longas no painel, inteiras no comando "eventos").
void desenharEventos(std::ostream& saida, const std::vector<Evento>& eventos, bool cortarLinhas) {
    if (eventos.empty()) {
        avisar(saida, "(nenhum evento registrado)");
        return;
    }
    for (const Evento& evento : eventos) {
        std::string linha = " " + formatarEvento(evento);
        saida << (cortarLinhas ? ajustar(linha, LARGURA) : linha) << '\n';
    }
}

// Comando "metricas": contadores (dos eventos) x medidores (do estado atual) + utilização por impressora.
void desenharMetricas(std::ostream& saida, const Metricas& m, const FotoSistema& foto) {
    titulo(saida, "MÉTRICAS (contadores vêm dos eventos; medidores vêm do estado atual)");
    const size_t coluna = 44;
    std::vector<std::string> esquerda = {
        cor(cores::NEGRITO, "Contadores"),
        chaveValor("Trabalhos recebidos", m.recebidos, coluna),
        chaveValor("Trabalhos concluídos", m.concluidos, coluna),
        chaveValor("Trabalhos com falha (DLQ)", m.falhos, coluna),
        chaveValor("Trabalhos rejeitados (backpressure)", m.rejeitados, coluna),
        chaveValor("Interrupções", m.interrupcoes, coluna),
        chaveValor("Devoluções à fila (recuperações)", m.devolvidos, coluna),
        chaveValor("Reenvios da DLQ", m.reenviados, coluna),
        chaveValor("Quedas de worker (OFFLINE)", m.quedasDeWorker, coluna),
        chaveValor("Recuperações de worker", m.recuperacoesDeWorker, coluna),
        chaveValor("Páginas impressas", m.paginasImpressas, coluna),
    };
    std::vector<std::string> direita = {
        cor(cores::NEGRITO, "Medidores e desempenho"),
        chaveValor("Trabalhos pendentes (no spool)", m.pendentes, coluna),
        chaveValor("Trabalhos em execução", m.emExecucao, coluna),
        chaveValor("Tamanho atual da fila", m.tamanhoDaFila, coluna),
        chaveValor("Pico da fila", m.picoDaFila, coluna),
        chaveValor("Impressoras ativas / ocupadas", std::to_string(m.impressorasAtivas) + " / " +
                                                        std::to_string(m.impressorasOcupadas), coluna),
        chaveValor("Workers ativos / indisponíveis", std::to_string(m.workersOnline) + " / " +
                                                         std::to_string(m.workersIndisponiveis), coluna),
        chaveValor("Tempo médio de espera", segundos(m.tempos.esperaMedia), coluna),
        chaveValor("Tempo médio de retorno", segundos(m.tempos.retornoMedio), coluna),
        chaveValor("Tempo total (1ª chegada → último fim)", segundos(m.tempos.tempoTotal), coluna),
        chaveValor("Throughput", decimal(m.throughputPorMinuto) + " trab/min", coluna),
    };
    for (size_t i = 0; i < esquerda.size(); i++) {
        saida << ' ' << ajustar(esquerda[i], coluna) << "    " << direita[i] << '\n';
    }

    saida << '\n' << cor(cores::NEGRITO, " Utilização por impressora") << '\n';
    bool alguma = false;
    for (const FotoWorker& worker : foto.workers) {
        for (const FotoImpressora& impressora : worker.impressoras) {
            alguma = true;
            saida << "   " << ajustar(impressora.nome, 14) << ajustar(worker.nome, 12) << barra(impressora.utilizacao, 20)
                  << ' ' << ajustar(porcentagem(impressora.utilizacao), 5, true) << "   " << impressora.paginasImpressas
                  << " pág · " << impressora.trabalhosConcluidos << " concluído(s) · " << impressora.interrupcoes
                  << " interrupção(ões)\n";
        }
    }
    if (!alguma) avisar(saida, "(nenhuma impressora)");
}

// Comando "relatorio": a tabela do checkpoint (chegada, início, fim, espera e retorno de cada trabalho).
void desenharTabelaDeTempos(std::ostream& saida, const std::vector<TrabalhoImpressao>& trabalhos,
                            const ResumoDeTempos& resumo) {
    saida << cor(cores::CINZA, "   Trab  Arquivo             Pág  Impressora    Chegada   Início      Fim   Espera  Retorno")
          << '\n';
    for (const TrabalhoImpressao& t : trabalhos) {
        saida << "   " << ajustar(nomeDoTrabalho(t.id), 6) << ajustar(t.nomeArquivo, 18)
              << ajustar(std::to_string(t.totalPaginas), 5, true) << "  " << ajustar(t.impressora, 12)
              << ajustar(decimal(t.chegada), 9, true) << ajustar(decimal(t.inicio), 9, true)
              << ajustar(decimal(t.fim), 9, true) << ajustar(decimal(t.tempoDeEspera()), 9, true)
              << ajustar(decimal(t.tempoDeRetorno()), 9, true) << '\n';
    }
    saida << "   " << cor(cores::NEGRITO, "Espera média: " + segundos(resumo.esperaMedia) + "   Retorno médio: " +
                                              segundos(resumo.retornoMedio) + "   Tempo total: " +
                                              segundos(resumo.tempoTotal))
          << cor(cores::CINZA, "   (" + std::to_string(resumo.quantidade) + " trabalho(s), segundos simulados)")
          << '\n';
}
}
