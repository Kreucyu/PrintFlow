// =====================================================================================================
// ARQUIVO: FormatoGui.hpp
//
// O QUE É: pequenas funções que convertem números e textos do núcleo (std::string) para o tipo de texto
// do Qt (QString), já formatados para a tela. Não tem nada de SO aqui: é só apresentação.
// =====================================================================================================
#pragma once

#include <string>

#include <QString>

#include "nucleo/Formatacao.hpp"

// [C++] "inline" permite definir a função no .hpp (incluído por vários .cpp) sem erro de "definição
//       duplicada" na hora de juntar o programa.
inline QString qtexto(const std::string& texto) { return QString::fromStdString(texto); }
inline QString qdecimal(double valor, int casas = 1) { return QString::fromStdString(decimal(valor, casas)); }
inline QString qsegundos(double valor) { return QString::fromStdString(segundos(valor)); }
// Instante negativo significa "ainda não aconteceu": mostra um travessão.
inline QString qinstante(double valor) { return valor < 0 ? QString("—") : "t = " + qdecimal(valor) + " s"; }
// 0.756 -> "76%" (o + 0.5 arredonda para o inteiro mais próximo).
inline QString qporcento(double fracao) { return QString::number(static_cast<int>(fracao * 100.0 + 0.5)) + "%"; }
inline QString qtrabalho(int id) { return QString::fromStdString(nomeDoTrabalho(id)); }
