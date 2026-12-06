#include "std/common/productivity.hpp"
#include "std/api/api_module.hpp"

#include "network/http/server/api_functions.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "std/common/module_utils.hpp"

#include <cmath>
#include <stdexcept>

namespace {
    int portaServidor(const std::vector < Value > & argumentos, const std::string & nome) {
        ModuleUtils::quantidade(argumentos, 0, 1, nome);
        if (argumentos.empty())
        return 3000;
        const double porta = ModuleUtils::numero(argumentos, 0, nome);
        ParameterSpec port("port", {
            ValueType::NUMBER
            });
        port.minimum = 1;
        port.maximum = 65535;
        NativeValidation::parameter(argumentos[0], port, "api." + nome);
        if (porta != std::floor(porta))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "A porta deve ser um inteiro.", "api." + nome,
            "port", "INTEGER", "NUMBER", argumentos[0].toString());
        return static_cast < int >(porta);
    }

    Value criarServidorConfigurado(const std::vector < Value > & argumentos,
        const std::string & nome) {
        ModuleUtils::quantidade(argumentos, 0, 1, nome);
        if (argumentos.empty())
        return criarApiValor(3000);
        if (argumentos[0].tipo == ValueType::NUMBER)
        return criarApiValor(portaServidor(argumentos, nome));
        if (argumentos[0].tipo != ValueType::OBJECT ||!argumentos[0].objeto)
        throw std::runtime_error("ArgumentError: #api." + nome + " espera porta ou {host, port}.");
        Object * config = argumentos[0].objeto;
        int porta = 3000;
        std::string host = "127.0.0.1";
        FunctionSpec options;
        options.name = "api." + nome;
        ParameterSpec port("port", {
            ValueType::NUMBER
            });
        port.aliases = {
            "porta"
        };
        port.optional(Value::fromNumber(3000));
        port.minimum = 1;
        port.maximum = 65535;
        ParameterSpec bindHost("host", {
            ValueType::STRING
            });
        bindHost.optional(Value::fromString("127.0.0.1"));
        options.parameters = {
            port,
            bindHost
        };
        CallArguments fields;
        for (const auto & [key, value]: config->itens())
        fields.named.emplace(key, value);
        const auto values = options.bind(fields);
        if (values[0].numero != std::floor(values[0].numero))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "A porta deve ser um inteiro.", "api." + nome,
            "port", "INTEGER", "NUMBER", values[0].toString());
        porta = static_cast < int >(values[0].numero);
        host = values[1].texto;
        if (porta < 1 || porta > 65535)
        throw std::runtime_error("ArgumentError: porta HTTP deve estar entre 1 e 65535.");
        return criarApiValor(porta, host);
    }
}

Module * ApiModule::criar() {
    auto * modulo = new Module("api");

    // Servidor HTTP.
    FunctionSpec server;
    server.name = "servidor";
    server.aliases = {
        "criarApi",
        "criarServidor",
        "criar",
        "create",
        "createServer",
        "server"
    };
    ParameterSpec config("config", {
        ValueType::NUMBER,
        ValueType::OBJECT
        });
    config.optional(Value::fromNumber(3000));
    server.parameters = {
        config
    };
    server.returns.types = {
        ValueType::NATIVE_OBJECT
    };
    server.documentation = "Cria servidor HTTP real: porta ou {host, port/porta}.";
    modulo->definirNativo(std::move(server), [](const std::vector < Value > & argumentos) {
        return criarServidorConfigurado(argumentos, "servidor");
        });

    // Cliente HTTP.
    modulo->definirNativo("api", [](const std::vector < Value > & argumentos) {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.consultar(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString());
        });
    modulo->definirNativo("consultar", [](const std::vector < Value > & argumentos) {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.consultar(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString());
        });
    modulo->definirNativo("obter", [](const std::vector < Value > & argumentos) {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.obter(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString());
        });

    modulo->definirNativo("requisitar", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 2, 4, "api.requisitar");
            const std::string metodo = argumentos[0].toString();
            const std::string url = argumentos[1].toString();
            const Value corpo = argumentos.size() > 2?argumentos[2]: Value();
            const Value cabecalhos = argumentos.size() > 3?argumentos[3]: Value();
            return requisicaoValor(metodo, url, corpo, cabecalhos);
        });
    modulo->definirNativo("enviar", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.enviar");
            return requisicaoValor("POST", argumentos[0].toString(),
                argumentos[1], argumentos.size() > 2?argumentos[2]: Value());
        });
    modulo->definirNativo("enviarJson", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 2, 2, "api.enviarJson");
            auto * cabecalhosJson = new Object();
            cabecalhosJson->definir("Content-Type",
                Value::fromString("application/json; charset=utf-8"));
            return requisicaoValor("POST", argumentos[0].toString(),
                argumentos[1], Value::fromObject(cabecalhosJson));
        });
    modulo->definirNativo("atualizar", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.atualizar");
            return requisicaoValor("PUT", argumentos[0].toString(),
                argumentos[1], argumentos.size() > 2?argumentos[2]: Value());
        });
    modulo->definirNativo("modificar", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.modificar");
            return requisicaoValor("PATCH", argumentos[0].toString(),
                argumentos[1], argumentos.size() > 2?argumentos[2]: Value());
        });
    modulo->definirNativo("remover", [](const std::vector < Value > & argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 3, "api.remover");
            return requisicaoValor("DELETE", argumentos[0].toString(),
                argumentos.size() > 1?argumentos[1]: Value(),
                argumentos.size() > 2?argumentos[2]: Value());
        });

    jls::productivity::registerModule(*modulo, "api");
return modulo;
}
