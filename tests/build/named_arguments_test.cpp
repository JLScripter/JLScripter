#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

inline void jls_wait(std::chrono::milliseconds d) { if (d.count() < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(d); }
template <typename T> void jls_wait(T ms) { if (ms < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(ms))); }

inline std::ostream& operator<<(std::ostream& out, std::chrono::milliseconds d) { return out << d.count() << " ms"; }

auto teste(auto valor, auto limite = 100.000000) {
        return limite;
    }

auto conexao(auto ip, auto porta, auto timeout = std::chrono::milliseconds(static_cast<long long>((5.000000) * 1000))) {
        return timeout;
    }

int main() {
    auto limite = 7.000000;
    auto timeout = std::chrono::milliseconds(static_cast<long long>((5.000000) * 1000));
    std::cout << teste(10.000000, 100.000000) << '\n';
    std::cout << teste(10.000000, 100.000000) << '\n';
    std::cout << teste(10.000000, 200.000000) << '\n';
    std::cout << teste(10.000000, 300.000000) << '\n';
    std::cout << limite << '\n';
    std::cout << conexao(std::string("192.168.1.2"), 38472.000000, std::chrono::milliseconds(static_cast<long long>((2.000000) * 1000))) << '\n';
    std::cout << timeout << '\n';
    return 0;
}
