#pragma once

#include "std/net/net_module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <mutex>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
using JlsSocket = SOCKET;
constexpr JlsSocket JLS_SOCKET_INVALIDO = INVALID_SOCKET;
#else
using JlsSocket = int;
constexpr JlsSocket JLS_SOCKET_INVALIDO = -1;
#endif

class TcpClient final : public NativeObject
{
public:
    TcpClient(JlsSocket socket, NetModule::CallbackFactory callbackFactory);
    ~TcpClient() override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    JlsSocket socket;
    NetModule::CallbackFactory callbackFactory;
    std::mutex mutex;
    void fechar();
    std::string receber();
};

class TcpServer final : public NativeObject
{
public:
    TcpServer(unsigned short porta, NetModule::CallbackFactory callbackFactory);
    ~TcpServer() override;
    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    JlsSocket socket;
    unsigned short portaReal;
    NetModule::CallbackFactory callbackFactory;
    std::mutex mutex;
    void fechar();
};

class UdpSocket final : public NativeObject
{
public:
    UdpSocket();
    ~UdpSocket() override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    JlsSocket socket;
    std::mutex mutex;
    void fechar();
};
