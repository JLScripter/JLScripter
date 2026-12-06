#include "std/net/net_module.hpp"

#include "std/net/net_transport.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"

#include <array>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#include <iphlpapi.h>
#include <icmpapi.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
    void iniciarSockets()
    {
#ifdef _WIN32
        static const bool pronto = []
        { WSADATA dados{}; return WSAStartup(MAKEWORD(2, 2), &dados) == 0; }();
        if (!pronto)
            throw std::runtime_error("#net não conseguiu iniciar WinSock.");
#endif
    }

    std::string hostname()
    {
        iniciarSockets();
        std::array<char, 256> nome{};
        if (gethostname(nome.data(), static_cast<int>(nome.size())) != 0)
            throw std::runtime_error("#net.hostname falhou.");
        return nome.data();
    }

    std::vector<std::string> resolver(const std::string &host)
    {
        iniciarSockets();
        addrinfo dica{};
        dica.ai_family = AF_UNSPEC;
        dica.ai_socktype = SOCK_STREAM;
        addrinfo *resultado = nullptr;
        if (getaddrinfo(host.c_str(), nullptr, &dica, &resultado) != 0 || !resultado)
            throw std::runtime_error("#net.dns não encontrou: " + host);
        std::vector<std::string> ips;
        for (addrinfo *item = resultado; item; item = item->ai_next)
        {
            char ip[INET6_ADDRSTRLEN]{};
            const void *endereco = item->ai_family == AF_INET
                                       ? static_cast<const void *>(&reinterpret_cast<sockaddr_in *>(item->ai_addr)->sin_addr)
                                       : static_cast<const void *>(&reinterpret_cast<sockaddr_in6 *>(item->ai_addr)->sin6_addr);
            if (inet_ntop(item->ai_family, endereco, ip, sizeof(ip)) && std::find(ips.begin(), ips.end(), ip) == ips.end())
                ips.emplace_back(ip);
        }
        freeaddrinfo(resultado);
        if (ips.empty())
            throw std::runtime_error("#net.dns não encontrou endereço utilizável: " + host);
        return ips;
    }

    Value ping(const std::string &host)
    {
        auto *objeto = new Object();
#ifdef _WIN32
        const auto ips = resolver(host);
        IN_ADDR endereco{};
        if (InetPtonA(AF_INET, ips.front().c_str(), &endereco) != 1)
        {
            objeto->definir("online", Value::fromBoolean(false));
            objeto->definir("tempo", Value::null());
            return Value::fromObject(objeto);
        }
        HANDLE icmp = IcmpCreateFile();
        if (icmp == INVALID_HANDLE_VALUE)
            throw std::runtime_error("#net.ping não conseguiu abrir ICMP.");
        const char dados[] = "JLScript";
        std::array<unsigned char, sizeof(ICMP_ECHO_REPLY) + sizeof(dados) + 16> resposta{};
        const DWORD quantidade = IcmpSendEcho(icmp, endereco.S_un.S_addr, const_cast<char *>(dados), sizeof(dados), nullptr,
                                              resposta.data(), static_cast<DWORD>(resposta.size()), 1000);
        if (quantidade)
        {
            const auto *eco = reinterpret_cast<const ICMP_ECHO_REPLY *>(resposta.data());
            objeto->definir("online", Value::fromBoolean(eco->Status == IP_SUCCESS));
            objeto->definir("tempo", eco->Status == IP_SUCCESS ? Value::fromNumber(eco->RoundTripTime) : Value::null());
        }
        else
        {
            objeto->definir("online", Value::fromBoolean(false));
            objeto->definir("tempo", Value::null());
        }
        IcmpCloseHandle(icmp);
#else
        const auto inicio = std::chrono::steady_clock::now();
        const auto ips = resolver(host);
        const bool online = !ips.empty();
        objeto->definir("online", Value::fromBoolean(online));
        objeto->definir("tempo", online ? Value::fromNumber(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count()) : Value::null());
#endif
        return Value::fromObject(objeto);
    }
}

Module *NetModule::criar(CallbackFactory callbackFactory)
{
    iniciarSockets();
    auto *modulo = new Module("net");
    modulo->definirNativo("dns", [](const std::vector<Value> &a)
                          {
        ModuleUtils::quantidade(a, 1, 1, "net.dns"); const auto ips = resolver(ModuleUtils::texto(a, 0, "net.dns")); return Value::fromString(ips.front()); });
    modulo->definirNativo("hostname", [](const std::vector<Value> &a)
                          { ModuleUtils::quantidade(a, 0, 0, "net.hostname"); return Value::fromString(hostname()); });
    modulo->definirNativo("ipLocal", [](const std::vector<Value> &a)
                          { ModuleUtils::quantidade(a, 0, 0, "net.ipLocal"); return Value::fromString(resolver(hostname()).front()); });
    modulo->definirNativo("ping", [](const std::vector<Value> &a)
                          { ModuleUtils::quantidade(a, 1, 1, "net.ping"); return ping(ModuleUtils::texto(a, 0, "net.ping")); });
    modulo->definirAliasNativo("localIp", "ipLocal");

    auto *tcp = new Module("net.tcp");
    tcp->definirNativo("conectar", [callbackFactory](const std::vector<Value> &a)
                       {
        ModuleUtils::quantidade(a, 2, 2, "net.tcp.conectar");
        const std::string host = ModuleUtils::texto(a, 0, "net.tcp.conectar");
        const double p = ModuleUtils::numero(a, 1, "net.tcp.conectar");
        if (p < 1 || p > 65535 || p != static_cast<unsigned short>(p)) throw std::runtime_error("ArgumentError: porta TCP inválida.");
        JlsSocket socketCliente = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socketCliente == JLS_SOCKET_INVALIDO) throw std::runtime_error("#net.tcp.conectar não conseguiu criar socket.");
        addrinfo dica{}; dica.ai_family = AF_INET; dica.ai_socktype = SOCK_STREAM; addrinfo *resultado = nullptr;
        const std::string porta = std::to_string(static_cast<unsigned short>(p));
        if (getaddrinfo(host.c_str(), porta.c_str(), &dica, &resultado) != 0 || !resultado || connect(socketCliente, resultado->ai_addr, static_cast<int>(resultado->ai_addrlen)) != 0)
        {
            if (resultado) freeaddrinfo(resultado);
#ifdef _WIN32
            closesocket(socketCliente);
#else
            close(socketCliente);
#endif
            throw std::runtime_error("#net.tcp.conectar falhou em " + host + ":" + porta + ".");
        }
        freeaddrinfo(resultado);
        return Value::fromNative(std::make_shared<TcpClient>(socketCliente, callbackFactory)); });
    tcp->definirNativo("servidor", [callbackFactory](const std::vector<Value> &a)
                       {
        ModuleUtils::quantidade(a, 1, 1, "net.tcp.servidor");
        const double p = ModuleUtils::numero(a, 0, "net.tcp.servidor");
        if (p < 0 || p > 65535 || p != static_cast<unsigned short>(p)) throw std::runtime_error("ArgumentError: porta TCP inválida.");
        return Value::fromNative(std::make_shared<TcpServer>(static_cast<unsigned short>(p), callbackFactory)); });
    tcp->definirAliasNativo("connect", "conectar");
    tcp->definirAliasNativo("server", "servidor");
    modulo->definir("tcp", Value::fromModule(tcp));

    auto *udp = new Module("net.udp");
    udp->definirNativo("criar", [](const std::vector<Value> &a)
                       { ModuleUtils::quantidade(a, 0, 0, "net.udp.criar"); return Value::fromNative(std::make_shared<UdpSocket>()); });
    udp->definirAliasNativo("create", "criar");
    modulo->definir("udp", Value::fromModule(udp));
    return modulo;
}
