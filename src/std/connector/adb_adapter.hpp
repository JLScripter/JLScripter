#pragma once

#include "std/connector/connection.hpp"
#include "platform/external_process.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct AdbDevice
{
    std::string serial;
    ConnectionState estado = ConnectionState::ERROR;
    std::unordered_map<std::string, std::string> metadata;
};

class AdbAdapter : public std::enable_shared_from_this<AdbAdapter>
{
public:
    AdbAdapter();

    bool disponivel() const;
    const std::string &executavel() const;
    ExternalProcessResult versao(std::uint32_t timeoutMs = 3000) const;
    std::vector<AdbDevice> listar(std::uint32_t timeoutMs = 5000) const;
    ConnectionState verificar(const std::string &serial, std::uint32_t timeoutMs) const;
    ExternalProcessResult conectarIp(const std::string &endereco, std::uint16_t porta, std::uint32_t timeoutMs) const;
    ExternalProcessResult parearIp(
        const std::string &endereco,
        std::uint16_t porta,
        const std::string &codigo,
        std::uint32_t timeoutMs) const;
    ExternalProcessResult desconectar(const std::string &alvo, std::uint32_t timeoutMs) const;
    ExternalProcessResult executarNoDispositivo(
        const std::string &serial,
        const std::vector<std::string> &argumentos,
        std::uint32_t timeoutMs) const;

    static bool identificadorValido(const std::string &identificador);

private:
    std::string caminhoAdb;
    ExternalProcessResult executar(const std::vector<std::string> &argumentos, std::uint32_t timeoutMs) const;
};
