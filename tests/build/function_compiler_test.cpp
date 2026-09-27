#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

inline void jls_wait(std::chrono::milliseconds d) { if (d.count() < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(d); }
template <typename T> void jls_wait(T ms) { if (ms < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(ms))); }

inline std::ostream& operator<<(std::ostream& out, std::chrono::milliseconds d) { return out << d.count() << " ms"; }

auto dobro(auto numero) {
        return (numero * 2.000000);
    }

int main() {
    auto incrementar = [=](auto numero) mutable {
        return (numero + 1.000000);
    };
    std::cout << dobro(incrementar(4.000000)) << '\n';
    return 0;
}
