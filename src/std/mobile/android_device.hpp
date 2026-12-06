#pragma once

#include "std/mobile/mobile_device.hpp"

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <chrono>

class AndroidDevice final : public MobileDevice
{
public:
    explicit AndroidDevice(std::shared_ptr<Connection> conexao);

    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    struct Cached { std::string text; std::chrono::steady_clock::time_point expiry; };
    mutable std::recursive_mutex cacheMutex;
    mutable std::map<std::string,Cached> cache;
    std::string consultarTexto(const std::vector<std::string> &argumentos, const std::string &recurso) const;
    Value bateria(bool ingles) const;
    Value armazenamento(bool ingles) const;
    Value memoria(bool ingles) const;
    Value capacidades(bool ingles) const;
    Value estatisticas(bool ingles) const;
};
