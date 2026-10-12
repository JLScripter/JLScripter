#include "std/connector/usb_connection.hpp"

#include <utility>

UsbConnection::UsbConnection(
    ConnectionState estado,
    std::string identificador,
    std::uint32_t timeoutMs,
    std::unordered_map<std::string, std::string> metadata,
    std::vector<std::string> capacidades,
    std::shared_ptr<AdbAdapter> adb,
    StateProbe probe)
    : Connection(ConnectionTransport::USB, estado, "usb", std::move(identificador), timeoutMs,
                 std::move(metadata), std::move(capacidades), std::move(adb), std::move(probe))
{
}
