// =============================================================================
// deadlock_didatico.cpp — EXEMPLO ISOLADO (não faz parte do PrintFlow).
//
// Mostra um deadlock de verdade e como evitá-lo. Usa os nomes do PrintFlow só
// para facilitar a comparação.
//
// As 4 condições de Coffman (todas presentes na versão ERRADA):
//   1. Exclusão mútua  : cada mutex só pode ter um dono.
//   2. Reter e esperar : cada thread segura um mutex e espera o outro.
//   3. Não preempção   : ninguém tira o mutex de quem o segura.
//   4. Espera circular : A espera B, e B espera A.
//
// A versão CERTA quebra a condição 4: as duas threads pegam as travas na
// MESMA ORDEM (é exatamente a regra usada no PrintFlow: registro -> fila).
//
// Para o programa não travar para sempre, a versão errada usa try_lock_for
// com tempo limite: depois de 2 s cada thread "desiste" e avisa.
//
// Compilar:  g++ -std=c++20 -pthread exemplos/deadlock_didatico.cpp -o deadlock_didatico
// =============================================================================
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>

using namespace std::chrono_literals;

std::timed_mutex mutexRegistro;  // recurso 1
std::timed_mutex mutexFila;      // recurso 2
std::mutex mutexTela;            // só para as mensagens não se misturarem

void dizer(const std::string& texto) {
    std::lock_guard<std::mutex> trava(mutexTela);
    std::cout << texto << std::endl;
}

// ----- Versão ERRADA: ordens opostas ------------------------------------------
void threadA_errada() {
    std::unique_lock<std::timed_mutex> registro(mutexRegistro);
    dizer("[A] peguei o REGISTRO; agora quero a FILA...");
    std::this_thread::sleep_for(100ms);  // dá tempo de B pegar a FILA
    std::unique_lock<std::timed_mutex> fila(mutexFila, std::defer_lock);
    if (!fila.try_lock_for(2s)) {
        dizer("[A] esperei 2 s pela FILA, que está com B... e B espera o REGISTRO, que está comigo: DEADLOCK!");
        return;  // desiste (num deadlock real, esperaria para sempre)
    }
    dizer("[A] consegui as duas travas");
}

void threadB_errada() {
    std::unique_lock<std::timed_mutex> fila(mutexFila);
    dizer("[B] peguei a FILA; agora quero o REGISTRO...");
    std::this_thread::sleep_for(100ms);
    std::unique_lock<std::timed_mutex> registro(mutexRegistro, std::defer_lock);
    if (!registro.try_lock_for(2s)) {
        dizer("[B] esperei 2 s pelo REGISTRO, que está com A... e A espera a FILA, que está comigo: DEADLOCK!");
        return;
    }
    dizer("[B] consegui as duas travas");
}

// ----- Versão CERTA: mesma ordem para todos (registro -> fila) ---------------------
void threadCerta(const std::string& nome) {
    std::unique_lock<std::timed_mutex> registro(mutexRegistro);
    std::this_thread::sleep_for(100ms);
    std::unique_lock<std::timed_mutex> fila(mutexFila);
    dizer("[" + nome + "] peguei REGISTRO e depois FILA, na ordem combinada: sem deadlock");
}

int main() {
    std::cout << "=== 1) ORDEM DE TRAVAS OPOSTA (espera circular) ===\n";
    {
        std::thread a(threadA_errada);
        std::thread b(threadB_errada);
        a.join();
        b.join();
    }

    std::cout << "\n=== 2) MESMA ORDEM DE TRAVAS (a espera circular fica impossível) ===\n";
    {
        std::thread a(threadCerta, "A");
        std::thread b(threadCerta, "B");
        a.join();
        b.join();
    }
    std::cout << "\nConclusão: basta quebrar UMA das 4 condições de Coffman. O PrintFlow quebra a espera\n"
                 "circular usando sempre a mesma ordem: mutexRegistro -> (mutex da impressora | mutexFila).\n";
    return 0;
}
