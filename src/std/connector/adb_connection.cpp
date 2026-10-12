#include "std/connector/adb_connection.hpp"

#include "std/connector/adb_adapter.hpp"

#include <utility>

AdbConnection::AdbConnection(
    ConnectionState estado,
    std::string endereco,
    std::uint16_t porta,
    std::uint32_t timeoutMs,
    std::unordered_map<std::string, std::string> metadata,
    std::vector<std::string> capacidades,
    std::shared_ptr<AdbAdapter> adb,
    StateProbe probe,
    DisconnectAction disconnectAction)
    : Connection(ConnectionTransport::ADB, estado, endereco,
                 endereco + ":" + std::to_string(porta), timeoutMs,
                 std::move(metadata), std::move(capacidades), std::move(adb),
                 std::move(probe), porta, std::move(disconnectAction))
{
}
