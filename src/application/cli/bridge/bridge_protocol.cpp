#include "application/cli/bridge/bridge_protocol.hpp"
#include "tooling/package/package_metadata.hpp"
#include "runtime/core/object.hpp"
#include <algorithm>
#include <stdexcept>
#include <set>

namespace jls::bridge
{
    std::string BridgeProtocol::quote(const std::string &value) { return packages::quote(value); }
    bool BridgeProtocol::sameSecret(const std::string &first, const std::string &second)
    {
        if (first.size() != 64 || second.size() != 64)
            return false;
        unsigned int difference = 0;
        for (std::size_t i = 0; i < 64; ++i)
            difference |= static_cast<unsigned char>(first[i]) ^ static_cast<unsigned char>(second[i]);
        return difference == 0;
    }
    Message BridgeProtocol::decode(const std::string &frame)
    {
        if (frame.empty() || frame.size() > maximumFrame)
            throw std::invalid_argument("Tamanho de mensagem invalido.");
        packages::JsonDocument document(frame);
        const auto &root = document.value;
        if (root.tipo != ValueType::OBJECT || !root.objeto || root.objeto->ordem().size() > 16)
            throw std::invalid_argument("Mensagem invalida.");
        static const std::set<std::string> allowed{"protocolVersion", "type", "id", "op", "path", "token", "workspace", "trusted", "explicitAction", "client", "clientVersion", "sessionId", "capabilities", "runtimeVersion", "pid"};
        for (const auto &key : root.objeto->ordem())
            if (!allowed.count(key))
                throw std::invalid_argument("Campo de protocolo desconhecido.");
        const auto version = packages::field(root, "protocolVersion");
        if (version.tipo != ValueType::NUMBER || version.numero != 1)
            throw std::invalid_argument("Versao de protocolo incompativel.");
        const auto text = [&](const char *key, bool required = false)
        {
            const auto value = packages::textField(root, key, required);
            if (value.size() > 32768 || value.find('\0') != std::string::npos)
                throw std::invalid_argument("Campo de texto invalido.");
            return value;
        };
        const auto flag = [&](const char *key)
        {
            const auto value = packages::field(root, key);
            if (value.tipo == ValueType::NULL_VALUE)
                return false;
            if (value.tipo != ValueType::BOOLEAN)
                throw std::invalid_argument("Campo booleano invalido.");
            return value.booleano;
        };
        Message result;
        result.type = text("type", true);
        if (result.type == "hello")
        {
            if (text("client", true) != "vscode")
                throw std::invalid_argument("Cliente local desconhecido.");
            result.token = text("token", true);
            result.workspace = text("workspace", true);
            result.trusted = flag("trusted");
        }
        else if (result.type == "request")
        {
            result.id = text("id", true);
            result.operation = text("op", true);
            result.path = text("path");
            result.explicitAction = flag("explicitAction");
            if (result.id.empty() || result.id.size() > 64 || !std::all_of(result.id.begin(), result.id.end(), [](unsigned char c)
                                                                           { return std::isalnum(c) || c == '-' || c == '_'; }))
                throw std::invalid_argument("Identificador invalido.");
            if (result.operation != "runFile" && result.operation != "stop" && result.operation != "status")
                throw std::invalid_argument("Operacao local nao permitida.");
        }
        else
            throw std::invalid_argument("Tipo de mensagem nao permitido.");
        return result;
    }
}
