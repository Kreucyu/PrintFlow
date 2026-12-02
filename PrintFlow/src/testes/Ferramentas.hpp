// =====================================================================================================
// ARQUIVO: Ferramentas.hpp
//
// O QUE É: as ferramentas usadas por todos os cenários de teste:
//   - Verificacao: conta e imprime as verificações (✔/✘), parecido com os Assert do JUnit / xUnit;
//   - SistemaDeTeste: um PrintFlow com funções extras de espera e medição;
//   - funções para esperar uma condição, rodar threads em paralelo e procurar itens na foto.
// =====================================================================================================
#pragma once

#include <cstddef>
#include <functional>
#include <optional>   // std::optional<T> = "pode ter um valor ou não" (≈ Optional<T> do Java / T? do C#)
#include <string>
#include <vector>

#include "nucleo/PrintFlow.hpp"
#include "testes/Cenarios.hpp"

namespace cenarios {
class Verificacao {
public:
    void passo(const std::string& texto);                        // título de uma etapa do cenário
    void info(const std::string& texto);                         // linha informativa (cinza)
    void verificar(bool condicao, const std::string& descricao); // ≈ assertTrue(condicao, descricao)

    // O cenário passa se teve pelo menos uma verificação e TODAS deram certo.
    bool passou() const { return total > 0 && aprovadas == total; }
    std::string placar() const { return std::to_string(aprovadas) + "/" + std::to_string(total); }

private:
    int total = 0;
    int aprovadas = 0;
};

// [C++] ": public PrintFlow" = herda do PrintFlow (≈ "extends PrintFlow"), ganhando todos os métodos dele.
class SistemaDeTeste : public PrintFlow {
public:
    explicit SistemaDeTeste(const Configuracao& config, bool mostrarEventos = true);

    bool esperarConcluidos(size_t quantidade) const;   // espera N trabalhos concluídos
    bool esperarImpressao(int idImpressora) const;     // espera a impressora começar a imprimir algo
    double medirEncerramento();                        // encerra e devolve quanto tempo levou (ms)
};

Configuracao configuracaoDeTeste(double msPorSegundoSimulado);
std::vector<PedidoDeImpressao> criarLote(const std::string& nome, int quantidade, int paginas);
bool esperarAte(const std::function<bool()>& condicao);
void emParalelo(int quantidade, const std::function<void(int)>& tarefa);
bool proximo(double medido, double esperado, double tolerancia);
void imprimirTabela(const std::vector<TrabalhoImpressao>& trabalhos, const ResumoDeTempos& resumo);

// Procuram um item na foto; devolvem "vazio" (std::nullopt ≈ null) se não acharem.
std::optional<FotoImpressora> acharImpressora(const FotoSistema& foto, int id);
std::optional<FotoWorker> acharWorker(const FotoSistema& foto, int id);
std::optional<FotoProcesso> acharProcesso(const FotoSistema& foto, const std::string& nome);
std::optional<TrabalhoImpressao> acharTrabalho(const std::vector<TrabalhoImpressao>& lista,
                                               const std::string& arquivo);

// Cada arquivo de cenários devolve a sua parte do catálogo.
std::vector<Cenario> cenariosBasicos();
std::vector<Cenario> cenariosDeRobustez();
}
