#pragma once

#include "std/connector/connection.hpp"

class BluetoothConnection final : public Connection
{
public:
    BluetoothConnection(
        ConnectionState estado,
        std::string endereco,
        std::string identificador,
        std::uint32_t timeoutMs,
        std::unordered_map<std::string, std::string> metadata = {});
};
