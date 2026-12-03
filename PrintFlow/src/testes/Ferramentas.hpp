#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "nucleo/PrintFlow.hpp"
#include "testes/Cenarios.hpp"

namespace cenarios {
class Verificacao {
public:
    void passo(const std::string& texto);
    void info(const std::string& texto);
    void verificar(bool condicao, const std::string& descricao);

    bool passou() const { return total > 0 && aprovadas == total; }
    std::string placar() const { return std::to_string(aprovadas) + "/" + std::to_string(total); }

private:
    int total = 0;
    int aprovadas = 0;
};

class SistemaDeTeste : public PrintFlow {
public:
    explicit SistemaDeTeste(const Configuracao& config, bool mostrarEventos = true);

    bool esperarConcluidos(size_t quantidade) const;
    bool esperarImpressao(int idImpressora) const;
    double medirEncerramento();
};

Configuracao configuracaoDeTeste(double msPorSegundoSimulado);
std::vector<PedidoDeImpressao> criarLote(const std::string& nome, int quantidade, int paginas);
bool esperarAte(const std::function<bool()>& condicao);
void emParalelo(int quantidade, const std::function<void(int)>& tarefa);
bool proximo(double medido, double esperado, double tolerancia);
void imprimirTabela(const std::vector<TrabalhoImpressao>& trabalhos, const ResumoDeTempos& resumo);

std::optional<FotoImpressora> acharImpressora(const FotoSistema& foto, int id);
std::optional<FotoWorker> acharWorker(const FotoSistema& foto, int id);
std::optional<FotoProcesso> acharProcesso(const FotoSistema& foto, const std::string& nome);
std::optional<TrabalhoImpressao> acharTrabalho(const std::vector<TrabalhoImpressao>& lista,
                                               const std::string& arquivo);

std::vector<Cenario> cenariosBasicos();
std::vector<Cenario> cenariosDeRobustez();
}
