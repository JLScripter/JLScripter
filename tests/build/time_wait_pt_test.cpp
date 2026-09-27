#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

inline void jls_wait(std::chrono::milliseconds d) { if (d.count() < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(d); }
template <typename T> void jls_wait(T ms) { if (ms < 0) throw std::runtime_error("duracao negativa"); std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(ms))); }

inline std::ostream& operator<<(std::ostream& out, std::chrono::milliseconds d) { return out << d.count() << " ms"; }

int main() {
    std::cout << std::string("A") << '\n';
    jls_wait(std::chrono::milliseconds(static_cast<long long>((1.000000) * 1000)));
    jls_wait(std::chrono::milliseconds(static_cast<long long>((100.000000) * 1)));
    jls_wait(std::chrono::milliseconds(static_cast<long long>((1.000000) * 1000)));
    auto minuto = std::chrono::milliseconds(static_cast<long long>((1.000000) * 60000));
    std::cout << minuto << '\n';
    std::cout << std::string("B") << '\n';
    return 0;
}
