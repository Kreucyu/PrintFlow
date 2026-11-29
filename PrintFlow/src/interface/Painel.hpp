#pragma once
// =============================================================================
// Painel — funções que DESENHAM informações no terminal (o "Grafana" do projeto).
//
// Só apresentação: recebe fotos/métricas prontas e escreve texto colorido.
// Nada aqui altera o sistema. Se o painel tiver um bug visual, a impressão
// continua correta.
//
// Cores: códigos ANSI ("\x1b[32m" = verde...). Podem ser desligadas com
// --sem-cores (útil se o terminal não suportar).
// =============================================================================
#include <ostream>
#include <string>
#include <vector>

#include "monitoramento/Metricas.hpp"
#include "monitoramento/Relatorio.hpp"

namespace painel {

// ----- Cores --------------------------------------------------------------------
namespace cores {
inline const char* const RESET = "\x1b[0m";
inline const char* const NEGRITO = "\x1b[1m";
inline const char* const VERMELHO = "\x1b[31m";
inline const char* const VERDE = "\x1b[32m";
inline const char* const AMARELO = "\x1b[33m";
inline const char* const AZUL = "\x1b[34m";
inline const char* const MAGENTA = "\x1b[35m";
inline const char* const CIANO = "\x1b[36m";
inline const char* const CINZA = "\x1b[90m";
}  // namespace cores

void ativarCores(bool ativas);
std::string cor(const char* codigo, const std::string& texto);

// ----- Texto (contam caracteres UTF-8, não bytes) ------------------------------------
size_t larguraVisivel(const std::string& texto);
std::string ajustar(const std::string& texto, size_t largura, bool alinharADireita = false);
std::string barra(double fracao, int largura);

// Escreve uma linha inteira de uma vez, protegida por mutex, para que linhas
// de threads diferentes (log ao vivo + testes) não se misturem.
void imprimirLinha(const std::string& linha);

// ----- Seções -----------------------------------------------------------------------
void limparTela(std::ostream& saida);
void titulo(std::ostream& saida, const std::string& texto);
void desenharPainel(std::ostream& saida, const FotoSistema& foto, const Metricas& metricas);
void desenharWorkersEImpressoras(std::ostream& saida, const FotoSistema& foto);
void desenharFila(std::ostream& saida, const FotoSistema& foto, size_t maximo);
void desenharProcessos(std::ostream& saida, const FotoSistema& foto);
void desenharDLQ(std::ostream& saida, const FotoSistema& foto);
void desenharEventos(std::ostream& saida, const std::vector<Evento>& eventos, bool cortarLinhas);
void desenharMetricas(std::ostream& saida, const Metricas& metricas, const FotoSistema& foto);
void desenharTabelaDeTempos(std::ostream& saida, const std::vector<TrabalhoImpressao>& trabalhos,
                            const ResumoDeTempos& resumo);

std::string formatarEvento(const Evento& evento);
const char* corDoEvento(TipoEvento tipo);

}  // namespace painel
