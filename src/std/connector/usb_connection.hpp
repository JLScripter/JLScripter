#pragma once

#include "std/connector/connection.hpp"

class UsbConnection final : public Connection
{
public:
    UsbConnection(
        ConnectionState estado,
        std::string identificador,
        std::uint32_t timeoutMs,
        std::unordered_map<std::string, std::string> metadata = {},
        std::vector<std::string> capacidades = {},
        std::shared_ptr<AdbAdapter> adb = {},
        StateProbe probe = {});
};
