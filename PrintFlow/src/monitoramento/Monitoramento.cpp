#include "monitoramento/Monitoramento.hpp"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <ctime>

const char* nomeDoTipo(TipoEvento tipo) {
    switch (tipo) {
        case TipoEvento::SISTEMA:                   return "SISTEMA";
        case TipoEvento::PROCESSO_CRIADO:           return "PROCESSO_CRIADO";
        case TipoEvento::PROCESSO_ENCERRADO:        return "PROCESSO_ENCERRADO";
        case TipoEvento::TRABALHO_RECEBIDO:         return "TRABALHO_RECEBIDO";
        case TipoEvento::FILA_CHEIA:                return "FILA_CHEIA";
        case TipoEvento::TRABALHO_REJEITADO:        return "TRABALHO_REJEITADO";
        case TipoEvento::TRABALHO_INICIADO:         return "TRABALHO_INICIADO";
        case TipoEvento::TRABALHO_CONCLUIDO:        return "TRABALHO_CONCLUIDO";
        case TipoEvento::TRABALHO_INTERROMPIDO:     return "TRABALHO_INTERROMPIDO";
        case TipoEvento::TRABALHO_DEVOLVIDO:        return "TRABALHO_DEVOLVIDO";
        case TipoEvento::TRABALHO_NA_DLQ:           return "TRABALHO_NA_DLQ";
        case TipoEvento::TRABALHO_REENVIADO:        return "TRABALHO_REENVIADO";
        case TipoEvento::IMPRESSORA_ADICIONADA:     return "IMPRESSORA_ADICIONADA";
        case TipoEvento::IMPRESSORA_REMOVIDA:       return "IMPRESSORA_REMOVIDA";
        case TipoEvento::IMPRESSORA_COM_FALHA:      return "IMPRESSORA_COM_FALHA";
        case TipoEvento::IMPRESSORA_REPARADA:       return "IMPRESSORA_REPARADA";
        case TipoEvento::WORKER_ADICIONADO:         return "WORKER_ADICIONADO";
        case TipoEvento::WORKER_REMOVIDO:           return "WORKER_REMOVIDO";
        case TipoEvento::WORKER_FALHA_SIMULADA:     return "WORKER_FALHA_SIMULADA";
        case TipoEvento::WORKER_VOLTOU_A_RESPONDER: return "WORKER_VOLTOU_A_RESPONDER";
        case TipoEvento::WORKER_DEGRADADO:          return "WORKER_DEGRADADO";
        case TipoEvento::WORKER_OFFLINE:            return "WORKER_OFFLINE";
        case TipoEvento::WORKER_RECUPERANDO:        return "WORKER_RECUPERANDO";
        case TipoEvento::WORKER_RECUPERADO:         return "WORKER_RECUPERADO";
        case TipoEvento::WORKER_NORMALIZADO:        return "WORKER_NORMALIZADO";
    }
    return "?";
}

CategoriaEvento categoriaDoEvento(TipoEvento tipo) {
    switch (tipo) {
        case TipoEvento::TRABALHO_RECEBIDO:
        case TipoEvento::TRABALHO_INICIADO:
        case TipoEvento::TRABALHO_CONCLUIDO:
        case TipoEvento::TRABALHO_INTERROMPIDO:  // interrupção nem sempre é falha (remoção)
            return CategoriaEvento::TRABALHO;
        case TipoEvento::FILA_CHEIA:
        case TipoEvento::TRABALHO_REJEITADO:
        case TipoEvento::TRABALHO_NA_DLQ:
        case TipoEvento::IMPRESSORA_COM_FALHA:
        case TipoEvento::WORKER_FALHA_SIMULADA:
        case TipoEvento::WORKER_DEGRADADO:
        case TipoEvento::WORKER_OFFLINE:
            return CategoriaEvento::FALHA;
        case TipoEvento::TRABALHO_DEVOLVIDO:
        case TipoEvento::TRABALHO_REENVIADO:
        case TipoEvento::IMPRESSORA_REPARADA:
        case TipoEvento::WORKER_VOLTOU_A_RESPONDER:
        case TipoEvento::WORKER_RECUPERANDO:
        case TipoEvento::WORKER_RECUPERADO:
        case TipoEvento::WORKER_NORMALIZADO:
            return CategoriaEvento::RECUPERACAO;
        case TipoEvento::IMPRESSORA_ADICIONADA:
        case TipoEvento::IMPRESSORA_REMOVIDA:
            return CategoriaEvento::IMPRESSORA;
        case TipoEvento::WORKER_ADICIONADO:
        case TipoEvento::WORKER_REMOVIDO:
            return CategoriaEvento::WORKER;
        case TipoEvento::PROCESSO_CRIADO:
        case TipoEvento::PROCESSO_ENCERRADO:
            return CategoriaEvento::PROCESSO;
        case TipoEvento::SISTEMA:
            return CategoriaEvento::SISTEMA;
    }
    return CategoriaEvento::SISTEMA;
}

const char* nomeDaCategoria(CategoriaEvento categoria) {
    switch (categoria) {
        case CategoriaEvento::TRABALHO:    return "Trabalho";
        case CategoriaEvento::IMPRESSORA:  return "Impressora";
        case CategoriaEvento::WORKER:      return "Worker";
        case CategoriaEvento::FALHA:       return "Falha";
        case CategoriaEvento::RECUPERACAO: return "Recuperação";
        case CategoriaEvento::PROCESSO:    return "Processo";
        case CategoriaEvento::SISTEMA:     return "Sistema";
    }
    return "?";
}

// Horário de parede formatado. Só aparece nos logs (nunca nas métricas).
static std::string horarioDeParede() {
    auto agora = std::chrono::system_clock::now();
    std::time_t segundos = std::chrono::system_clock::to_time_t(agora);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &segundos);
#else
    localtime_r(&segundos, &local);
#endif
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       agora.time_since_epoch()).count() % 1000;
    char texto[40];
    std::strftime(texto, sizeof(texto), "%Y-%m-%d %H:%M:%S", &local);
    char completo[48];
    std::snprintf(completo, sizeof(completo), "%s.%03lld", texto, ms);
    return completo;
}

Monitoramento::Monitoramento(const Relogio& relogio, int maximoDeEventos, bool ativo)
    : relogio(relogio),
      maximoDeEventos(maximoDeEventos > 0 ? static_cast<size_t>(maximoDeEventos) : 1),
      ativo(ativo) {}

void Monitoramento::registrar(TipoEvento tipo, const std::string& origem, const std::string& mensagem) {
    if (!ativo) return;  // monitoramento desligado: o sistema segue funcionando

    std::lock_guard<std::mutex> trava(mutex);  // ---- REGIÃO CRÍTICA ----
    Evento evento;
    evento.sequencia = proximaSequencia++;
    evento.dataHora = horarioDeParede();
    evento.tempoSimulado = relogio.agora();
    evento.tipo = tipo;
    evento.origem = origem;
    evento.mensagem = mensagem;

    contagens[tipo]++;                       // métrica derivada do evento
    eventos.push_back(evento);
    if (eventos.size() > maximoDeEventos) eventos.pop_front();

    if (arquivoDeLog.is_open()) {
        char tempo[32];
        std::snprintf(tempo, sizeof(tempo), "%.2f", evento.tempoSimulado);
        arquivoDeLog << evento.dataHora << " | t=" << tempo << "s | "
                     << nomeDoTipo(tipo) << " | " << origem << " | " << mensagem << '\n';
        arquivoDeLog.flush();
        if (!arquivoDeLog) {
            // Não dá para registrar um evento aqui (seria recursão). Contamos a
            // falha e limpamos o erro para tentar de novo no próximo evento.
            falhasDoLog++;
            arquivoDeLog.clear();
        }
    }
    if (ouvinte) ouvinte(evento);  // Observer: avisa a interface (log ao vivo)
}

void Monitoramento::contarPaginaImpressa() {
    if (ativo) paginasImpressas++;  // operação atômica: dispensa mutex
}

long long Monitoramento::contagem(TipoEvento tipo) const {
    std::lock_guard<std::mutex> trava(mutex);
    auto encontrado = contagens.find(tipo);
    return encontrado == contagens.end() ? 0 : encontrado->second;
}

std::map<TipoEvento, long long> Monitoramento::todasAsContagens() const {
    std::lock_guard<std::mutex> trava(mutex);
    return contagens;
}

long long Monitoramento::totalDePaginasImpressas() const {
    return paginasImpressas.load();
}

std::vector<Evento> Monitoramento::eventosRecentes(size_t quantidade) const {
    std::lock_guard<std::mutex> trava(mutex);
    size_t inicio = eventos.size() > quantidade ? eventos.size() - quantidade : 0;
    return std::vector<Evento>(eventos.begin() + static_cast<std::ptrdiff_t>(inicio), eventos.end());
}

std::vector<Evento> Monitoramento::eventosDesde(long long sequencia) const {
    std::lock_guard<std::mutex> trava(mutex);
    std::vector<Evento> novos;
    for (const Evento& evento : eventos) {
        if (evento.sequencia > sequencia) novos.push_back(evento);
    }
    return novos;
}

void Monitoramento::definirAtivo(bool novoValor) {
    ativo = novoValor;
}

bool Monitoramento::estaAtivo() const {
    return ativo.load();
}

bool Monitoramento::abrirArquivoDeLog(const std::string& caminho) {
    std::lock_guard<std::mutex> trava(mutex);
    if (arquivoDeLog.is_open()) arquivoDeLog.close();  // abrir de novo sem fechar deixaria o stream com erro
    arquivoDeLog.clear();
    arquivoDeLog.open(caminho, std::ios::app);
    return arquivoDeLog.is_open();
}

long long Monitoramento::falhasDeGravacaoNoLog() const {
    std::lock_guard<std::mutex> trava(mutex);
    return falhasDoLog;
}

void Monitoramento::definirOuvinte(std::function<void(const Evento&)> novoOuvinte) {
    std::lock_guard<std::mutex> trava(mutex);
    ouvinte = std::move(novoOuvinte);
}
