// =====================================================================================================
// ARQUIVO: exemplos/deadlock_didatico.cpp  (programa separado: deadlock_didatico.exe)
//
// O QUE É:
//   Um exemplo ISOLADO de DEADLOCK, para mostrar na apresentação. Ele NÃO faz parte do PrintFlow: o
//   PrintFlow nunca entra em deadlock. Aqui duas threads fazem de propósito o que o PrintFlow evita.
//
// CONCEITOS DE SO:
//   [SO: DEADLOCK] as 4 condições de Coffman (todas precisam existir ao mesmo tempo):
//     1. exclusão mútua      (cada trava só tem um dono por vez)
//     2. reter e esperar     (a thread segura uma trava enquanto espera outra)
//     3. não preempção       (ninguém toma a trava de quem a segura)
//     4. espera circular     (A espera B, que espera A)
//   Basta quebrar UMA. O PrintFlow quebra a ESPERA CIRCULAR: todas as threads pegam as travas na mesma ordem.
//
// PARTE 1: A pega REGISTRO e depois quer FILA; B pega FILA e depois quer REGISTRO -> espera circular.
//          Para o programa não travar para sempre, cada uma espera no máximo 2 s e desiste (e avisa).
// PARTE 2: as duas pegam REGISTRO e depois FILA (mesma ordem) -> uma espera a outra terminar, sem deadlock.
// =====================================================================================================
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>

// [C++] Permite escrever durações como 100ms e 2s direto no código.
using namespace std::chrono_literals;

// [C++] std::timed_mutex = mutex que aceita "tentar travar por até X tempo" (try_lock_for).
//       Os nomes imitam as travas do PrintFlow só para facilitar a comparação.
std::timed_mutex mutexRegistro;
std::timed_mutex mutexFila;
std::mutex mutexTela;   // protege o console, para as frases das duas threads não se misturarem

// Escreve uma linha no console com exclusão mútua.
void dizer(const std::string& texto) {
    std::lock_guard<std::mutex> trava(mutexTela);
    std::cout << texto << std::endl;
}

// Thread A (ERRADA): REGISTRO -> FILA.
void threadA_errada() {
    // Pega o REGISTRO (exclusão mútua) e o SEGURA enquanto espera a FILA (reter e esperar).
    std::unique_lock<std::timed_mutex> registro(mutexRegistro);
    dizer("[A] peguei o REGISTRO; agora quero a FILA...");
    std::this_thread::sleep_for(100ms);   // dá tempo de B pegar a FILA (garante o deadlock no exemplo)
    // [C++] "std::defer_lock" = cria a trava SEM travar ainda; quem trava é o try_lock_for abaixo.
    std::unique_lock<std::timed_mutex> fila(mutexFila, std::defer_lock);
    // Tenta a FILA por até 2 s. B está com ela e espera o REGISTRO, que está com A: espera circular.
    if (!fila.try_lock_for(2s)) {
        dizer("[A] esperei 2 s pela FILA, que está com B... e B espera o REGISTRO, que está comigo: DEADLOCK!");
        return;   // desiste (num deadlock de verdade, as duas ficariam paradas para sempre)
    }
    dizer("[A] consegui as duas travas");
}

// Thread B (ERRADA): FILA -> REGISTRO (a ordem OPOSTA à da thread A).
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

// Versão CERTA: as duas threads usam a MESMA ordem (REGISTRO -> FILA). Quem chega depois espera no
// REGISTRO sem segurar nada; a espera circular fica impossível.
void threadCerta(const std::string& nome) {
    std::unique_lock<std::timed_mutex> registro(mutexRegistro);
    std::this_thread::sleep_for(100ms);
    std::unique_lock<std::timed_mutex> fila(mutexFila);
    dizer("[" + nome + "] peguei REGISTRO e depois FILA, na ordem combinada: sem deadlock");
}   // [C++] aqui "fila" e "registro" são destruídos e as travas são soltas sozinhas (RAII)

int main() {
    std::cout << "=== 1) ORDEM DE TRAVAS OPOSTA (espera circular) ===\n";
    {
        // [SO: THREAD] Cria e inicia as duas threads; [SO: JOIN] espera as duas terminarem.
        std::thread a(threadA_errada);
        std::thread b(threadB_errada);
        a.join();
        b.join();
    }

    std::cout << "\n=== 2) MESMA ORDEM DE TRAVAS (a espera circular fica impossível) ===\n";
    {
        // [C++] std::thread(funcao, argumento): o "A"/"B" é passado como parâmetro para threadCerta.
        std::thread a(threadCerta, "A");
        std::thread b(threadCerta, "B");
        a.join();
        b.join();
    }
    std::cout << "\nConclusão: basta quebrar UMA das 4 condições de Coffman. O PrintFlow quebra a espera\n"
                 "circular usando sempre a mesma ordem: mutexRegistro -> (mutex da impressora | mutexFila).\n";
    return 0;
}
