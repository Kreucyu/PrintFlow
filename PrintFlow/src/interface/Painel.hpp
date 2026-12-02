// =====================================================================================================
// ARQUIVO: Painel.hpp
//
// O QUE É: as funções que DESENHAM a CLI no terminal (painel, tabelas, fila, eventos, métricas), com
// cores ANSI. Tudo é desenhado a partir de uma FOTO (cópia) do sistema, nunca dos objetos de verdade.
// Não tem regra de negócio aqui: é só apresentação.
// =====================================================================================================
#pragma once

#include <ostream>   // std::ostream: "fluxo de saída" (pode ser o console ou um texto em memória)
#include <string>
#include <vector>

#include "monitoramento/Metricas.hpp"
#include "monitoramento/Relatorio.hpp"

// [C++] namespace painel: agrupa as funções (≈ uma classe só com métodos static em Java/C#).
namespace painel {
// Códigos ANSI de cor: o terminal entende "\x1b[31m" como "a partir daqui, texto vermelho" e "\x1b[0m"
// como "volte ao normal". ("\x1b" é o caractere ESC, código 27.)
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
}

void ativarCores(bool ativas);                                  // --sem-cores desliga
std::string cor(const char* codigo, const std::string& texto);  // "pinta" um texto

// Corta ou completa o texto com espaços até a largura pedida (para alinhar colunas).
std::string ajustar(const std::string& texto, size_t largura, bool alinharADireita = false);
std::string formatarEvento(const Evento& evento);
// Escreve uma linha no console com exclusão mútua (várias threads podem chamar ao mesmo tempo).
void imprimirLinha(const std::string& linha);

// Cada função desenha uma parte da tela no fluxo "saida".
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
}
