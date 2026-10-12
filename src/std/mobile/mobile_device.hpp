#pragma once

#include "std/connector/connection.hpp"

#include <memory>

// Base de dispositivos móveis. Ela conhece apenas a conexão fornecida pelo
// #connector; protocolos específicos permanecem nas subclasses.
class MobileDevice : public NativeObject
{
public:
    MobileDevice(std::string tipoNativo, std::shared_ptr<Connection> conexao);
    virtual ~MobileDevice() = default;

protected:
    std::shared_ptr<Connection> conexao;
};
