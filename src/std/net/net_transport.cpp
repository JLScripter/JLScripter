#include "std/net/net_transport.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/function.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
    void fecharSocket(JlsSocket socket)
    {
        if (socket == JLS_SOCKET_INVALIDO)
            return;
#ifdef _WIN32
        closesocket(socket);
#else
        close(socket);
#endif
    }

    std::runtime_error erroSocket(const std::string &operacao)
    {
#ifdef _WIN32
        return std::runtime_error("#net." + operacao + " falhou (socket " + std::to_string(WSAGetLastError()) + ").");
#else
        return std::runtime_error("#net." + operacao + " falhou: " + std::string(std::strerror(errno)) + ".");
#endif
    }

    sockaddr_in enderecoIpv4(const std::string &host, unsigned short porta)
    {
        addrinfo dica{};
        dica.ai_family = AF_INET;
        dica.ai_socktype = SOCK_STREAM;
        addrinfo *resultado = nullptr;
        const std::string portaTexto = std::to_string(porta);
        if (getaddrinfo(host.c_str(), portaTexto.c_str(), &dica, &resultado) != 0 || !resultado)
            throw std::runtime_error("#net não conseguiu resolver o endereço: " + host);
        sockaddr_in endereco = *reinterpret_cast<sockaddr_in *>(resultado->ai_addr);
        freeaddrinfo(resultado);
        return endereco;
    }

    unsigned short portaValida(const Value &valor, const std::string &operacao)
    {
        if (valor.tipo != ValueType::NUMBER || valor.numero < 0 || valor.numero > 65535 || valor.numero != static_cast<unsigned short>(valor.numero))
            throw std::runtime_error("ArgumentError: " + operacao + " recebeu porta inválida.");
        return static_cast<unsigned short>(valor.numero);
    }
}

TcpClient::TcpClient(JlsSocket novoSocket, NetModule::CallbackFactory fabrica)
    : NativeObject("net.tcp.cliente"), socket(novoSocket), callbackFactory(std::move(fabrica)) {}
TcpClient::~TcpClient() { fechar(); }
void TcpClient::fechar()
{
    if (socket != JLS_SOCKET_INVALIDO)
    {
        fecharSocket(socket);
        socket = JLS_SOCKET_INVALIDO;
    }
}

std::string TcpClient::receber()
{
    if (socket == JLS_SOCKET_INVALIDO)
        throw std::runtime_error("#net.tcp: conexão fechada.");
    std::array<char, 65536> buffer{};
    const int lidos = recv(socket, buffer.data(), static_cast<int>(buffer.size()), 0);
    if (lidos < 0)
        throw erroSocket("tcp.receber");
    return std::string(buffer.data(), buffer.data() + lidos);
}

bool TcpClient::possuiMetodo(const std::string &nome) const { return nome == "enviar" || nome == "send" || nome == "receber" || nome == "receive" || nome == "receberBytes" || nome == "receiveBytes" || nome == "fechar" || nome == "close" || nome == "on"; }
Value TcpClient::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    std::unique_lock<std::mutex> trava(mutex);
    if (nome == "enviar" || nome == "send")
    {
        ModuleUtils::quantidade(a, 1, 1, "net.tcp.enviar");
        const std::string dados = ModuleUtils::dadosBrutos(a[0], "net.tcp.enviar");
        if (socket == JLS_SOCKET_INVALIDO)
            throw std::runtime_error("#net.tcp: conexão fechada.");
        std::size_t enviados = 0;
        while (enviados < dados.size())
        {
            const auto remaining = std::min<std::size_t>(dados.size() - enviados, std::numeric_limits<int>::max());
            const int atual = send(socket, dados.data() + enviados, static_cast<int>(remaining), 0);
            if (atual <= 0)
                throw erroSocket("tcp.enviar");
            enviados += static_cast<std::size_t>(atual);
        }
        return Value::fromNumber(static_cast<double>(enviados));
    }
    if (nome == "receber" || nome == "receive")
    {
        ModuleUtils::quantidade(a, 0, 0, "net.tcp." + nome);
        return Value::fromString(receber());
    }
    if (nome == "receberBytes" || nome == "receiveBytes")
    {
        ModuleUtils::quantidade(a, 0, 0, "net.tcp." + nome);
        const auto data = receber();
        return Value::fromBytes(std::vector<std::uint8_t>(data.begin(), data.end()));
    }
    if (nome == "fechar" || nome == "close")
    {
        ModuleUtils::quantidade(a, 0, 0, "net.tcp." + nome);
        fechar();
        return Value::null();
    }
    if (nome == "on")
    {
        ModuleUtils::quantidade(a, 2, 2, "net.tcp.on");
        const std::string evento = ModuleUtils::texto(a, 0, "net.tcp.on");
        if (evento != "dados" && evento != "data")
            throw std::runtime_error("#net.tcp.on aceita apenas o evento 'dados/data'.");
        if (a[1].tipo != ValueType::FUNCTION || !a[1].funcao)
            throw std::runtime_error("ArgumentError: #net.tcp.on exige callback.");
        auto callback = callbackFactory(a[1].funcao);
        const std::string dados = receber();
        trava.unlock();
        callback({Value::fromString(dados)});
        return Value::null();
    }
    return NativeObject::executarMetodo(nome, a);
}

TcpServer::TcpServer(unsigned short porta, NetModule::CallbackFactory fabrica)
    : NativeObject("net.tcp.servidor"), socket(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)), portaReal(porta), callbackFactory(std::move(fabrica))
{
    if (socket == JLS_SOCKET_INVALIDO)
        throw erroSocket("tcp.servidor");
    int reutilizar = 1;
    setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reutilizar), sizeof(reutilizar));
    sockaddr_in endereco{};
    endereco.sin_family = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    endereco.sin_port = htons(porta);
    if (bind(socket, reinterpret_cast<sockaddr *>(&endereco), sizeof(endereco)) != 0 || listen(socket, SOMAXCONN) != 0)
    {
        fechar();
        throw erroSocket("tcp.servidor");
    }
    if (porta == 0)
    {
        socklen_t tamanho = sizeof(endereco);
        if (getsockname(socket, reinterpret_cast<sockaddr *>(&endereco), &tamanho) == 0)
            portaReal = ntohs(endereco.sin_port);
    }
}
TcpServer::~TcpServer() { fechar(); }
void TcpServer::fechar()
{
    if (socket != JLS_SOCKET_INVALIDO)
    {
        fecharSocket(socket);
        socket = JLS_SOCKET_INVALIDO;
    }
}
bool TcpServer::possuiPropriedade(const std::string &nome) const { return nome == "porta" || nome == "port"; }
Value TcpServer::obterPropriedade(const std::string &nome) const
{
    if (nome == "porta" || nome == "port")
        return Value::fromNumber(portaReal);
    return NativeObject::obterPropriedade(nome);
}
bool TcpServer::possuiMetodo(const std::string &nome) const { return nome == "on" || nome == "fechar" || nome == "close"; }
Value TcpServer::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    std::unique_lock<std::mutex> trava(mutex);
    if (nome == "fechar" || nome == "close")
    {
        ModuleUtils::quantidade(a, 0, 0, "net.tcp.servidor." + nome);
        fechar();
        return Value::null();
    }
    if (nome == "on")
    {
        ModuleUtils::quantidade(a, 2, 2, "net.tcp.servidor.on");
        const std::string evento = ModuleUtils::texto(a, 0, "net.tcp.servidor.on");
        if (evento != "conexao" && evento != "connection")
            throw std::runtime_error("#net.tcp.servidor.on aceita apenas 'conexao/connection'.");
        if (a[1].tipo != ValueType::FUNCTION || !a[1].funcao)
            throw std::runtime_error("ArgumentError: evento de conexão exige callback.");
        sockaddr_in remoto{};
        socklen_t tamanho = sizeof(remoto);
        JlsSocket cliente = accept(socket, reinterpret_cast<sockaddr *>(&remoto), &tamanho);
        if (cliente == JLS_SOCKET_INVALIDO)
            throw erroSocket("tcp.servidor.on");
        auto clienteObjeto = std::make_shared<TcpClient>(cliente, callbackFactory);
        trava.unlock();
        callbackFactory(a[1].funcao)({Value::fromNative(clienteObjeto)});
        return Value::null();
    }
    return NativeObject::executarMetodo(nome, a);
}

UdpSocket::UdpSocket() : NativeObject("net.udp"), socket(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP))
{
    if (socket == JLS_SOCKET_INVALIDO)
        throw erroSocket("udp.criar");
}
UdpSocket::~UdpSocket() { fechar(); }
void UdpSocket::fechar()
{
    if (socket != JLS_SOCKET_INVALIDO)
    {
        fecharSocket(socket);
        socket = JLS_SOCKET_INVALIDO;
    }
}
bool UdpSocket::possuiMetodo(const std::string &nome) const { return nome == "enviar" || nome == "send" || nome == "fechar" || nome == "close"; }
Value UdpSocket::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    std::lock_guard<std::mutex> trava(mutex);
    if (nome == "fechar" || nome == "close")
    {
        ModuleUtils::quantidade(a, 0, 0, "net.udp." + nome);
        fechar();
        return Value::null();
    }
    if (nome == "enviar" || nome == "send")
    {
        ModuleUtils::quantidade(a, 3, 3, "net.udp.enviar");
        const std::string host = ModuleUtils::texto(a, 0, "net.udp.enviar");
        const auto porta = portaValida(a[1], "net.udp.enviar");
        const std::string dados = ModuleUtils::dadosBrutos(a[2], "net.udp.enviar");
        if (dados.size() > 65507)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                                 "Datagrama excede o limite IPv4 UDP de 65507 bytes.", "net.udp.send", "data");
        if (socket == JLS_SOCKET_INVALIDO)
            throw JLRuntimeError(JLErrorCode::HTTP, "Socket UDP fechado.", "net.udp.send");
        sockaddr_in endereco = enderecoIpv4(host, porta);
        const int enviados = sendto(socket, dados.data(), static_cast<int>(dados.size()), 0, reinterpret_cast<sockaddr *>(&endereco), sizeof(endereco));
        if (enviados < 0)
            throw erroSocket("udp.enviar");
        return Value::fromNumber(enviados);
    }
    return NativeObject::executarMetodo(nome, a);
}
