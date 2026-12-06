#include "application/cli/wasm_serve.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <iterator>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#endif
#include <array>
namespace JlsWasm {
namespace fs = std::filesystem;
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket invalidSocket = INVALID_SOCKET;
inline void closeSocket(Socket s) { closesocket(s); }
#else
using Socket = int;
constexpr Socket invalidSocket = -1;
inline void closeSocket(Socket s) { close(s); }
#endif
struct SocketGuard {
    Socket value;
    ~SocketGuard() { if (value != invalidSocket) closeSocket(value); }
};
int serve(unsigned short port) {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2,2), &data)) throw std::runtime_error("WASM: WSAStartup falhou");
    struct Cleanup { ~Cleanup(){ WSACleanup(); } } cleanup;
#endif
    const auto root = fs::canonical("dist");
    SocketGuard listener{socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)};
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (listener.value == invalidSocket || bind(listener.value, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(listener.value, 8) != 0)
        throw std::runtime_error("WASM: nao foi possivel abrir 127.0.0.1:"+std::to_string(port));
    std::cout << "Preview HTTP: http://127.0.0.1:" << port << " (Ctrl+C para sair)\n" << std::flush;
    for (;;) {
        SocketGuard client{accept(listener.value, nullptr, nullptr)};
        if (client.value == invalidSocket) break;
#ifdef _WIN32
        DWORD timeout = 2000;
#else
        timeval timeout{2,0};
#endif
        setsockopt(client.value, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        setsockopt(client.value, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        std::array<char,8192> buf{};
        auto count = recv(client.value, buf.data(), static_cast<int>(buf.size()), 0);
        if (count <= 0) continue;
        std::istringstream request(std::string(buf.data(), count));
        std::string method, path, version;
        request >> method >> path >> version;
        std::string file, mime;
        if (path == "/" || path == "/index.html") { file="index.html"; mime="text/html; charset=utf-8"; }
        else if (path == "/loader.js") { file="loader.js"; mime="text/javascript"; }
        else if (path == "/example.wasm") { file="example.wasm"; mime="application/wasm"; }
        else if (path == "/manifest.json" || path == "/build-report.json") { file=path.substr(1); mime="application/json"; }
        else if (path == "/manifest.webmanifest") { file="manifest.webmanifest"; mime="application/manifest+json"; }
        else if (path == "/pwa-icon-192.png" || path == "/pwa-icon-512.png") { file=path.substr(1); mime="image/png"; }
        else if (path == "/pwa-icon.svg") { file="pwa-icon.svg"; mime="image/svg+xml"; }
        else if (path == "/pwa-register.js") { file="pwa-register.js"; mime="text/javascript"; }
        else if (path == "/service-worker.js") { file="service-worker.js"; mime="text/javascript"; }
        else if (path == "/assets/style.css" && !fs::is_symlink(root/"assets")) { file="assets/style.css"; mime="text/css"; }
        std::string body="Not found", status="404 Not Found";
        if (method == "GET" && !file.empty() && !fs::is_symlink(root/file) && fs::is_regular_file(root/file) && fs::file_size(root/file)<=16*1024*1024) {
            std::ifstream in(root/file,std::ios::binary);
            if(in) { body.assign(std::istreambuf_iterator<char>(in),{}); status="200 OK"; }
        }
        auto response="HTTP/1.1 "+status+"\r\nContent-Type: "+(status=="200 OK"?mime:"text/plain")+"\r\nContent-Length: "+std::to_string(body.size())+"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-cache\r\n\r\n"+body;
        size_t sent=0;
        while(sent<response.size()) {
#ifdef _WIN32
            auto n=send(client.value,response.data()+sent,static_cast<int>(response.size()-sent),0);
#else
            auto n=send(client.value,response.data()+sent,response.size()-sent,MSG_NOSIGNAL);
#endif
            if(n<=0) break;
            sent+=n;
        }
    }
    return 0;
}
}
