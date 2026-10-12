#include "std/connector/bluetooth_connection.hpp"

#include <utility>

BluetoothConnection::BluetoothConnection(
    ConnectionState estado,
    std::string endereco,
    std::string identificador,
    std::uint32_t timeoutMs,
    std::unordered_map<std::string, std::string> metadata)
    : Connection(ConnectionTransport::BLUETOOTH, estado, std::move(endereco),
                 std::move(identificador), timeoutMs, std::move(metadata))
{
}
