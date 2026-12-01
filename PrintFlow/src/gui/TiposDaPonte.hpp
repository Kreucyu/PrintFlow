#pragma once
// =============================================================================
// TiposDaPonte — os "objetos" que circulam entre a GUI e o núcleo.
//
//   Simulacao      : um PrintFlow + seu número + sua configuração.
//   PacoteDeEstado : uma FOTO completa do sistema, pronta para a GUI desenhar.
//   AcaoDeComando  : um pedido da GUI ("remova a impressora 3") que será
//                    executado na thread do Executor.
//
// REGRAS DE CICLO DE VIDA (leia antes de mexer na ponte):
//   1. A Simulacao é compartilhada por std::shared_ptr entre o Executor e o
//      Coletor. Ela só é destruída quando os DOIS a soltam.
//   2. Quem ENCERRA a simulação (PrintFlow::encerrar) é sempre o Executor,
//      ANTES de soltar a referência. Assim a destruição, em qualquer thread que
//      solte a última referência, nunca precisa esperar thread nenhuma.
//   3. A GUI nunca guarda referência forte (shared_ptr) à Simulacao. Ela só
//      recebe PacoteDeEstado, que contém CÓPIAS, nunca ponteiros para o núcleo.
//   4. O PacoteDeEstado é IMUTÁVEL depois de criado (shared_ptr<const ...>):
//      como ninguém escreve nele, ler em outra thread é seguro sem trava.
// =============================================================================
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <QMetaType>
#include <QString>

#include "monitoramento/Metricas.hpp"
#include "nucleo/PrintFlow.hpp"

struct Simulacao {
    Simulacao(int numero, const Configuracao& config) : id(numero), configuracao(config), sistema(config) {}

    const int id;                     // 1, 2, 3... (muda a cada "Nova simulação")
    const Configuracao configuracao;  // fixa durante toda a simulação (opção B: sem mudar o relógio)
    PrintFlow sistema;                // o núcleo de verdade, sem nenhuma alteração
    std::atomic<bool> encerrada{false};
};
using SimulacaoPtr = std::shared_ptr<Simulacao>;
using SimulacaoFraca = std::weak_ptr<Simulacao>;

struct PacoteDeEstado {
    int idSimulacao = 0;
    bool simulacaoEncerrada = false;
    Configuracao configuracao;
    FotoSistema foto;                  // cópia do estado (PrintFlow::foto)
    Metricas metricas;                 // calcularMetricas(foto): a MESMA função da CLI
    std::vector<Evento> eventosNovos;  // eventos desde o pacote anterior
    long long eventosPerdidos = 0;     // eventos que o núcleo já tinha descartado (lacuna)
    long long eventosDescartados = 0;  // eventos que o COLETOR descartou (a GUI não deu conta)
};
using PacotePtr = std::shared_ptr<const PacoteDeEstado>;

struct ResultadoComando {
    bool ok = true;
    QString mensagem;

    static ResultadoComando sucesso(const QString& texto = QString()) { return {true, texto}; }
    static ResultadoComando falha(const QString& texto) { return {false, texto}; }
};

// Um comando da GUI. Roda na thread do Executor e recebe o PrintFlow por
// referência. REGRA: a função só pode capturar VALORES (ids, números, textos),
// nunca ponteiros para widgets ou para objetos do núcleo.
using AcaoDeComando = std::function<ResultadoComando(PrintFlow&)>;

Q_DECLARE_METATYPE(SimulacaoPtr)
Q_DECLARE_METATYPE(SimulacaoFraca)
Q_DECLARE_METATYPE(PacotePtr)

// Registra os tipos acima no sistema de metatipos do Qt (necessário para
// passá-los em sinais entre threads). Chamado uma vez pela PonteNucleo.
inline void registrarTiposDaPonte() {
    qRegisterMetaType<SimulacaoPtr>("SimulacaoPtr");
    qRegisterMetaType<SimulacaoFraca>("SimulacaoFraca");
    qRegisterMetaType<PacotePtr>("PacotePtr");
}
