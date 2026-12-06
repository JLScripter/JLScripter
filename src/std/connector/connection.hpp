#pragma once

#include "runtime/core/native_object.hpp"

#include <cstdint>
#include <chrono>
#include <mutex>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class AdbAdapter;

enum class ConnectionTransport
{
    TCP,
    ADB,
    USB,
    BLUETOOTH
};
enum class ConnectionState
{
    CONNECTED,
    DISCONNECTED,
    UNAUTHORIZED,
    OFFLINE,
    TIMEOUT,
    UNAVAILABLE,
    ERROR,
    UNSUPPORTED,
    CLOSED
};

std::string nomeTransporte(ConnectionTransport transporte);
std::string nomeEstado(ConnectionState estado);
std::string nomeEstadoIngles(ConnectionState estado);

class Connection : public NativeObject
{
public:
    using StateProbe = std::function<ConnectionState()>;
    using DisconnectAction = std::function<void()>;

    Connection(
        ConnectionTransport transporte,
        ConnectionState estado,
        std::string endereco,
        std::string identificador,
        std::uint32_t timeoutMs,
        std::unordered_map<std::string, std::string> metadata = {},
        std::vector<std::string> capacidades = {},
        std::shared_ptr<AdbAdapter> adb = {},
        StateProbe probe = {},
        std::uint16_t porta = 0,
        DisconnectAction disconnectAction = {});

    ConnectionTransport transporte() const;
    ConnectionState estadoAtual(bool atualizar=true);
    const std::string &enderecoAtual() const;
    const std::string &identificadorAtual() const;
    std::uint32_t timeout() const;
    std::uint16_t portaAtual() const;
    bool conectado();
    bool encerrada() const;
    void fechar();
    void desconectar();
    const std::unordered_map<std::string, std::string> &metadata() const;
    const std::vector<std::string> &capacidadesAtuais();
    std::shared_ptr<AdbAdapter> adb() const;

    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    mutable std::recursive_mutex stateMutex;
    std::chrono::steady_clock::time_point lastProbe=std::chrono::steady_clock::now();
    ConnectionTransport transporteValor;
    ConnectionState estadoValor;
    std::string enderecoValor;
    std::string identificadorValor;
    std::uint32_t timeoutMs;
    std::unordered_map<std::string, std::string> metadataValor;
    std::vector<std::string> capacidadesValor;
    std::shared_ptr<AdbAdapter> adbValor;
    StateProbe probeEstado;
    std::uint16_t portaValor;
    DisconnectAction acaoDesconectar;
};
