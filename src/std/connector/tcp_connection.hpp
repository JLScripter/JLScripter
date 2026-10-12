#pragma once

#include "std/connector/connection.hpp"

#include <cstdint>
#include <memory>
#include <string>

class TcpConnection final : public Connection
{
public:
    static std::shared_ptr<TcpConnection> conectar(
        const std::string &endereco,
        std::uint16_t porta,
        std::uint32_t timeoutMs);

private:
    TcpConnection(
        ConnectionState estado,
        std::string endereco,
        std::uint16_t porta,
        std::uint32_t timeoutMs,
        std::string ultimoErro,
        StateProbe probe,
        DisconnectAction disconnectAction);
};
