#pragma once

#include "std/mobile/mobile_device.hpp"

#include <memory>
#include <string>
#include <vector>

class AndroidDevice final : public MobileDevice
{
public:
    explicit AndroidDevice(std::shared_ptr<Connection> conexao);

    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    std::string consultarTexto(const std::vector<std::string> &argumentos, const std::string &recurso) const;
    Value bateria(bool ingles) const;
    Value armazenamento(bool ingles) const;
    Value memoria(bool ingles) const;
    Value capacidades(bool ingles) const;
    Value estatisticas(bool ingles) const;
};
