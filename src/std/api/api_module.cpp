#include "api_module.hpp"

#include "../../api/api_functions.hpp"
#include "../../runtime/object.hpp"
#include "../common/module_utils.hpp"

#include <cmath>
#include <stdexcept>

namespace
{
    int portaServidor(const std::vector<Value> &argumentos, const std::string &nome)
    {
        ModuleUtils::quantidade(argumentos, 0, 1, nome);
        if (argumentos.empty())
            return 3000;
        const double porta = ModuleUtils::numero(argumentos, 0, nome);
        if (!std::isfinite(porta) || porta != std::floor(porta) || porta < 1 || porta > 65535)
            throw std::runtime_error("ArgumentError: #api." + nome + " exige porta inteira entre 1 e 65535.");
        return static_cast<int>(porta);
    }
}

Module *ApiModule::criar()
{
    auto *modulo = new Module("api");

    // Servidor HTTP.
    modulo->definirNativo("criarApi", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "criarApi")); });
    modulo->definirNativo("criarServidor", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "criarServidor")); });
    modulo->definirNativo("servidor", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "servidor")); });
    modulo->definirNativo("criar", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "criar")); });
    modulo->definirNativo("create", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "create")); });
    modulo->definirNativo("server", [](const std::vector<Value> &argumentos)
                          { return criarApiValor(portaServidor(argumentos, "server")); });

    // Cliente HTTP.
    modulo->definirNativo("api", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.consultar(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString()); });
    modulo->definirNativo("consultar", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.consultar(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString()); });
    modulo->definirNativo("obter", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() != 1)
            throw std::runtime_error("api.obter(url) espera uma URL HTTPS.");
        return consultarUrlValor(argumentos[0].toString()); });

    modulo->definirNativo("requisitar", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 2, 4, "api.requisitar");
        const std::string metodo = argumentos[0].toString();
        const std::string url = argumentos[1].toString();
        const Value corpo = argumentos.size() > 2 ? argumentos[2] : Value();
        const Value cabecalhos = argumentos.size() > 3 ? argumentos[3] : Value();
        return requisicaoValor(metodo, url, corpo, cabecalhos); });
    modulo->definirNativo("enviar", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.enviar");
        return requisicaoValor("POST", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("enviarJson", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 2, 2, "api.enviarJson");
        auto *cabecalhosJson = new Object();
        cabecalhosJson->definir("Content-Type", Value::fromString("application/json; charset=utf-8"));
        return requisicaoValor("POST", argumentos[0].toString(),
                               argumentos[1], Value::fromObject(cabecalhosJson)); });
    modulo->definirNativo("atualizar", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.atualizar");
        return requisicaoValor("PUT", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("modificar", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 2, 3, "api.modificar");
        return requisicaoValor("PATCH", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("remover", [](const std::vector<Value> &argumentos)
                          {
        ModuleUtils::quantidade(argumentos, 1, 3, "api.remover");
        return requisicaoValor("DELETE", argumentos[0].toString(),
                               argumentos.size() > 1 ? argumentos[1] : Value(),
                               argumentos.size() > 2 ? argumentos[2] : Value()); });

    return modulo;
}
