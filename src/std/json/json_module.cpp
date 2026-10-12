#include "std/json/json_module.hpp"

#include "std/json/json_parser.hpp"
#include "std/common/module_utils.hpp"

#include <stdexcept>

Module *JsonModule::criar()
{
    auto *modulo = new Module("json");

    FunctionSpec parse;
    parse.name = "parsear";
    parse.aliases = {"parse"};
    parse.parameters = {ParameterSpec("text", {ValueType::STRING})};
    parse.parameters[0].aliases = {"texto"};
    parse.documentation = "Converte texto JSON em valor JLScript.";
    modulo->definirNativo(std::move(parse), [](const std::vector<Value> &argumentos) {
        return jsonParsear(argumentos[0].texto);
    });
    FunctionSpec stringify;
    stringify.name = "stringificar";
    stringify.aliases = {"stringify"};
    stringify.parameters = {ParameterSpec("value")};
    stringify.parameters[0].aliases = {"valor"};
    stringify.returns.types = {ValueType::STRING};
    stringify.documentation = "Serializa um valor JLScript para JSON.";
    modulo->definirNativo(std::move(stringify), [](const std::vector<Value> &argumentos) {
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

    modulo->definirAliasNativo("validate", "validar");
    return modulo;
}
