#include "api_module.hpp"

#include "../../api/api_functions.hpp"
#include "../../runtime/object.hpp"

#include <stdexcept>

Module *ApiModule::criar()
{
    auto *modulo = new Module("api");

    // Servidor HTTP.
    modulo->definirNativo("criarApi", [](const std::vector<Value> &argumentos)
                          {
        const int porta = argumentos.empty() ? 3000 : static_cast<int>(argumentos[0].numero);
        return criarApiValor(porta); });
    modulo->definirNativo("criarServidor", [](const std::vector<Value> &argumentos)
                          {
        const int porta = argumentos.empty() ? 3000 : static_cast<int>(argumentos[0].numero);
        return criarApiValor(porta); });
    modulo->definirNativo("servidor", [](const std::vector<Value> &argumentos)
                          {
        const int porta = argumentos.empty() ? 3000 : static_cast<int>(argumentos[0].numero);
        return criarApiValor(porta); });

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
        if (argumentos.size() < 2)
            throw std::runtime_error("api.requisitar(metodo, url[, corpo[, cabecalhos]]) espera ao menos 2 argumentos.");
        const std::string metodo = argumentos[0].toString();
        const std::string url = argumentos[1].toString();
        const Value corpo = argumentos.size() > 2 ? argumentos[2] : Value();
        const Value cabecalhos = argumentos.size() > 3 ? argumentos[3] : Value();
        return requisicaoValor(metodo, url, corpo, cabecalhos); });
    modulo->definirNativo("enviar", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() < 2)
            throw std::runtime_error("api.enviar(url, corpo[, cabecalhos]) espera ao menos 2 argumentos.");
        return requisicaoValor("POST", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("enviarJson", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() < 2)
            throw std::runtime_error("api.enviarJson(url, objeto) espera ao menos 2 argumentos.");
        auto *cabecalhosJson = new Object();
        cabecalhosJson->definir("Content-Type", Value::fromString("application/json; charset=utf-8"));
        return requisicaoValor("POST", argumentos[0].toString(),
                               argumentos[1], Value::fromObject(cabecalhosJson)); });
    modulo->definirNativo("atualizar", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() < 2)
            throw std::runtime_error("api.atualizar(url, corpo[, cabecalhos]) espera ao menos 2 argumentos.");
        return requisicaoValor("PUT", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("modificar", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() < 2)
            throw std::runtime_error("api.modificar(url, corpo[, cabecalhos]) espera ao menos 2 argumentos.");
        return requisicaoValor("PATCH", argumentos[0].toString(),
                               argumentos[1], argumentos.size() > 2 ? argumentos[2] : Value()); });
    modulo->definirNativo("remover", [](const std::vector<Value> &argumentos)
                          {
        if (argumentos.size() < 1)
            throw std::runtime_error("api.remover(url) espera uma URL.");
        return requisicaoValor("DELETE", argumentos[0].toString(),
                               argumentos.size() > 1 ? argumentos[1] : Value(),
                               argumentos.size() > 2 ? argumentos[2] : Value()); });

    return modulo;
}
