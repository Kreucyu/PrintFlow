#pragma once

#include <string>

#include <QString>

#include "nucleo/Formatacao.hpp"

inline QString qtexto(const std::string& texto) { return QString::fromStdString(texto); }
inline QString qdecimal(double valor, int casas = 1) { return QString::fromStdString(decimal(valor, casas)); }
inline QString qsegundos(double valor) { return QString::fromStdString(segundos(valor)); }
inline QString qinstante(double valor) { return valor < 0 ? QString("—") : "t = " + qdecimal(valor) + " s"; }
inline QString qporcento(double fracao) { return QString::number(static_cast<int>(fracao * 100.0 + 0.5)) + "%"; }
inline QString qtrabalho(int id) { return QString::fromStdString(nomeDoTrabalho(id)); }
