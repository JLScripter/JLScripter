#include "json_module.hpp"

#include "json_parser.hpp"
#include "../common/module_utils.hpp"

#include <stdexcept>

Module *JsonModule::criar()
{
    auto *modulo = new Module("json");

    modulo->definirNativo("parsear", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "json.parsear");
        return jsonParsear(ModuleUtils::texto(argumentos, 0, "json.parsear"));
    });
    modulo->definirNativo("parse", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "json.parse");
        return jsonParsear(ModuleUtils::texto(argumentos, 0, "json.parse"));
    });
    modulo->definirNativo("stringificar", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "json.stringificar");
        return Value::fromString(jsonStringificar(argumentos[0]));
    });
    modulo->definirNativo("stringify", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "json.stringify");
        return Value::fromString(jsonStringificar(argumentos[0]));
    });
    modulo->definirNativo("validar", [](const std::vector<Value> &argumentos) {
        ModuleUtils::quantidade(argumentos, 1, 1, "json.validar");
        const std::string texto = ModuleUtils::texto(argumentos, 0, "json.validar");
        try
        {
            jsonParsear(texto);
            return Value::fromBoolean(true);
        }
        catch (const std::exception &)
        {
            return Value::fromBoolean(false);
        }
    });

    return modulo;
}
