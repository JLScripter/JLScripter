#pragma once

#include "std/connector/connection.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class AdbAdapter;

class AdbConnection final : public Connection
{
public:
    AdbConnection(
        ConnectionState estado,
        std::string endereco,
        std::uint16_t porta,
        std::uint32_t timeoutMs,
        std::unordered_map<std::string, std::string> metadata,
        std::vector<std::string> capacidades,
        std::shared_ptr<AdbAdapter> adb,
        StateProbe probe = {},
        DisconnectAction disconnectAction = {});
};
