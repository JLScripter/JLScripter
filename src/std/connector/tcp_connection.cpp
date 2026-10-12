#include "std/connector/tcp_connection.hpp"

#include <chrono>
#include <cstring>
#include <unordered_map>
#include <utility>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef ERROR
#undef ERROR
#endif
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
#ifdef _WIN32
    using Socket = SOCKET;
    constexpr Socket socketInvalido = INVALID_SOCKET;

    bool iniciarSockets()
    {
        static const bool iniciado = []
        {
            WSADATA dados{};
            return WSAStartup(MAKEWORD(2, 2), &dados) == 0;
        }();
        return iniciado;
    }

    void fecharSocket(Socket socket) { closesocket(socket); }
    int ultimoErroSocket() { return WSAGetLastError(); }
    bool erroEmProgresso(int erro)
    {
        return erro == WSAEWOULDBLOCK || erro == WSAEINPROGRESS || erro == WSAEINVAL;
    }
#else
    using Socket = int;
    constexpr Socket socketInvalido = -1;
    bool iniciarSockets() { return true; }
    void fecharSocket(Socket socket) { close(socket); }
    int ultimoErroSocket() { return errno; }
    bool erroEmProgresso(int erro) { return erro == EINPROGRESS || erro == EWOULDBLOCK; }
#endif

    struct SocketResource
    {
        explicit SocketResource(Socket valor) : socket(valor) {}
        ~SocketResource()
        {
            if (socket != socketInvalido)
                fecharSocket(socket);
        }
        void fechar()
        {
            if (socket != socketInvalido)
            {
                fecharSocket(socket);
                socket = socketInvalido;
            }
        }
        Socket socket;
    };

    std::string mensagemErroSocket(int codigo)
    {
#ifdef _WIN32
        if (codigo == WSAECONNREFUSED) return "Connection refused";
        if (codigo == WSAEHOSTUNREACH) return "Host unreachable";
        if (codigo == WSAENETUNREACH) return "Network unreachable";
        return "TCP socket error " + std::to_string(codigo);
#else
        return std::strerror(codigo);
#endif
    }

    ConnectionState sondarSocket(const std::shared_ptr<SocketResource> &recurso)
    {
        if (!recurso || recurso->socket == socketInvalido)
            return ConnectionState::DISCONNECTED;
        fd_set leitura;
        FD_ZERO(&leitura);
        FD_SET(recurso->socket, &leitura);
        timeval imediato{};
#ifdef _WIN32
        const int pronto = select(0, &leitura, nullptr, nullptr, &imediato);
#else
        const int pronto = select(recurso->socket + 1, &leitura, nullptr, nullptr, &imediato);
#endif
        if (pronto <= 0)
            return ConnectionState::CONNECTED;
        char byte = 0;
        const int recebido = recv(recurso->socket, &byte, 1, MSG_PEEK);
        if (recebido == 0)
            return ConnectionState::DISCONNECTED;
        if (recebido > 0)
            return ConnectionState::CONNECTED;
#ifdef _WIN32
        return WSAGetLastError() == WSAEWOULDBLOCK ? ConnectionState::CONNECTED : ConnectionState::ERROR;
#else
        return errno == EAGAIN || errno == EWOULDBLOCK ? ConnectionState::CONNECTED : ConnectionState::ERROR;
#endif
    }
}

TcpConnection::TcpConnection(
    ConnectionState estado,
    std::string endereco,
    std::uint16_t porta,
    std::uint32_t timeoutMs,
    std::string ultimoErro,
    StateProbe probe,
    DisconnectAction disconnectAction)
    : Connection(ConnectionTransport::TCP, estado, std::move(endereco), "", timeoutMs,
                 ultimoErro.empty() ? std::unordered_map<std::string, std::string>{}
                                     : std::unordered_map<std::string, std::string>{{"erro", std::move(ultimoErro)}},
                 estado == ConnectionState::CONNECTED ? std::vector<std::string>{"tcp"} : std::vector<std::string>{},
                 {}, std::move(probe), porta, std::move(disconnectAction))
{
}

std::shared_ptr<TcpConnection> TcpConnection::conectar(
    const std::string &endereco,
    std::uint16_t porta,
    std::uint32_t timeoutMs)
{
    if (!iniciarSockets())
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::ERROR, endereco, porta, timeoutMs,
            "Não foi possível inicializar a rede TCP.", {}, {}));

    const Socket socketTcp = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socketTcp == socketInvalido)
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::ERROR, endereco, porta, timeoutMs,
            mensagemErroSocket(ultimoErroSocket()), {}, {}));

    auto recurso = std::make_shared<SocketResource>(socketTcp);
#ifdef _WIN32
    u_long naoBloqueante = 1;
    ioctlsocket(socketTcp, FIONBIO, &naoBloqueante);
#else
    const int flags = fcntl(socketTcp, F_GETFL, 0);
    fcntl(socketTcp, F_SETFL, flags | O_NONBLOCK);
#endif

    sockaddr_in destino{};
    destino.sin_family = AF_INET;
    destino.sin_port = htons(porta);
    if (inet_pton(AF_INET, endereco.c_str(), &destino.sin_addr) != 1)
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::ERROR, endereco, porta, timeoutMs,
            "Invalid IPv4 address", {}, [recurso] { recurso->fechar(); }));

    const int conectado = connect(socketTcp, reinterpret_cast<sockaddr *>(&destino), sizeof(destino));
    if (conectado != 0 && !erroEmProgresso(ultimoErroSocket()))
    {
        const std::string erro = mensagemErroSocket(ultimoErroSocket());
        recurso->fechar();
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::ERROR, endereco, porta, timeoutMs, erro, {}, {}));
    }

    fd_set escrita, excecao;
    FD_ZERO(&escrita);
    FD_ZERO(&excecao);
    FD_SET(socketTcp, &escrita);
    FD_SET(socketTcp, &excecao);
    timeval espera{};
    espera.tv_sec = static_cast<long>(timeoutMs / 1000);
    espera.tv_usec = static_cast<long>((timeoutMs % 1000) * 1000);
#ifdef _WIN32
    const int pronto = select(0, nullptr, &escrita, &excecao, &espera);
#else
    const int pronto = select(socketTcp + 1, nullptr, &escrita, &excecao, &espera);
#endif
    if (pronto == 0)
    {
        recurso->fechar();
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::TIMEOUT, endereco, porta, timeoutMs,
            "Connection timed out after " + std::to_string(timeoutMs) + " ms", {}, {}));
    }

    int codigo = 0;
#ifdef _WIN32
    int tamanho = sizeof(codigo);
#else
    socklen_t tamanho = sizeof(codigo);
#endif
    if (pronto < 0 || getsockopt(socketTcp, SOL_SOCKET, SO_ERROR,
                                 reinterpret_cast<char *>(&codigo), &tamanho) != 0 || codigo != 0)
    {
        if (codigo == 0) codigo = ultimoErroSocket();
        const std::string erro = mensagemErroSocket(codigo);
        recurso->fechar();
        return std::shared_ptr<TcpConnection>(new TcpConnection(
            ConnectionState::ERROR, endereco, porta, timeoutMs, erro, {}, {}));
    }

    return std::shared_ptr<TcpConnection>(new TcpConnection(
        ConnectionState::CONNECTED, endereco, porta, timeoutMs, "",
        [recurso] { return sondarSocket(recurso); },
        [recurso] { recurso->fechar(); }));
}
