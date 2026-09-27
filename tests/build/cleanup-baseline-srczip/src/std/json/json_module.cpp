#include "json_module.hpp"

#include "json_parser.hpp"

#include <stdexcept>

Module *JsonModule::criar()
{
    auto *modulo = new Module("json");

    modulo->definirNativo("parsear", [](const std::vector<Value> &argumentos) {
        if (argumentos.empty())
            throw std::runtime_error("json.parsear(texto) espera um texto JSON.");
        return jsonParsear(argumentos[0].toString());
    });
    modulo->definirNativo("parse", [](const std::vector<Value> &argumentos) {
        if (argumentos.empty())
            throw std::runtime_error("json.parse(texto) espera um texto JSON.");
        return jsonParsear(argumentos[0].toString());
    });
    modulo->definirNativo("stringificar", [](const std::vector<Value> &argumentos) {
        if (argumentos.empty())
            throw std::runtime_error("json.stringificar(valor) espera um valor.");
        return Value::fromString(jsonStringificar(argumentos[0]));
    });
    modulo->definirNativo("stringify", [](const std::vector<Value> &argumentos) {
        if (argumentos.empty())
            throw std::runtime_error("json.stringify(valor) espera um valor.");
        return Value::fromString(jsonStringificar(argumentos[0]));
    });
    modulo->definirNativo("validar", [](const std::vector<Value> &argumentos) {
        if (argumentos.empty())
            throw std::runtime_error("json.validar(texto) espera um texto JSON.");
        try
        {
            jsonParsear(argumentos[0].toString());
            return Value::fromBoolean(true);
        }
        catch (const std::exception &)
        {
            return Value::fromBoolean(false);
        }
    });

    return modulo;
}
