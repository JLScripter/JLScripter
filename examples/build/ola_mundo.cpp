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
    auto i = std::string("ola mundo ");
    std::cout << i << '\n';
    return 0;
}
