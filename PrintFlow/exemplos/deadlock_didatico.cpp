#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>

using namespace std::chrono_literals;

std::timed_mutex mutexRegistro;
std::timed_mutex mutexFila;
std::mutex mutexTela;

void dizer(const std::string& texto) {
    std::lock_guard<std::mutex> trava(mutexTela);
    std::cout << texto << std::endl;
}

void threadA_errada() {
    std::unique_lock<std::timed_mutex> registro(mutexRegistro);
    dizer("[A] peguei o REGISTRO; agora quero a FILA...");
    std::this_thread::sleep_for(100ms);
    std::unique_lock<std::timed_mutex> fila(mutexFila, std::defer_lock);
    if (!fila.try_lock_for(2s)) {
        dizer("[A] esperei 2 s pela FILA, que está com B... e B espera o REGISTRO, que está comigo: DEADLOCK!");
        return;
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
