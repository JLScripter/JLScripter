#include "std/mobile/mobile_device.hpp"

#include <utility>

MobileDevice::MobileDevice(std::string tipoNativo, std::shared_ptr<Connection> conexaoRecebida)
    : NativeObject(std::move(tipoNativo)), conexao(std::move(conexaoRecebida))
{
}
