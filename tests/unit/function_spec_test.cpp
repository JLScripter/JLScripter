#include "runtime/core/module.hpp"
#include "diagnostics/runtime_error.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool value, const char *message)
{
    if (!value)
        throw std::runtime_error(message);
}

template <typename F>
static void fails(F function, const std::string &parameter = {})
{
    try
    {
        function();
    }
    catch (const JLRuntimeError &error)
    {
        check(error.code == JLErrorCode::ARGUMENT, "Categoria estruturada incorreta");
        check(parameter.empty() || error.parameter == parameter, "Parametro estruturado incorreto");
        return;
    }
    throw std::runtime_error("Argumento invalido foi aceito");
}

int main()
{
    try
    {
        Module module("unit");
        FunctionSpec spec;
        spec.name = "scale";
        spec.aliases = {"escalar"};
        ParameterSpec number("number", {ValueType::NUMBER, ValueType::DURATION});
        number.aliases = {"numero"};
        number.position = 0;
        number.minimum = 0;
        number.maximum = 100;
        ParameterSpec factor("factor", {ValueType::NUMBER});
        factor.optional(Value::fromNumber(2));
        spec.parameters = {number, factor};
        spec.returns.types = {ValueType::NUMBER};
        int calls = 0;
        module.definirNativo(spec, [&calls](const std::vector<Value> &values)
                             {
            ++calls;
            const auto &number = values[0];
            return Value::fromNumber((number.tipo == ValueType::DURATION ? number.duracaoMs : number.numero) * values[1].numero); });
        check(module.especificacao("scale") == module.especificacao("escalar"), "Aliases duplicaram contrato");
        check(module.executarNativo("escalar", std::vector<Value>{Value::fromNumber(5)}).numero == 10, "Default nao aplicado");
        check(module.executarNativo("scale", CallArguments{{}, {{"numero", Value::fromDuration(4)}}}).numero == 8, "Alias nomeado/uniao falhou");
        fails([&]
              { module.executarNativo("scale", std::vector<Value>{}); }, "number");
        fails([&]
              { module.executarNativo("scale", std::vector<Value>{Value::fromString("x")}); }, "number");
        fails([&]
              { module.executarNativo("scale", std::vector<Value>{Value::fromNumber(-1)}); }, "number");
        fails([&]
              { module.executarNativo("scale", std::vector<Value>{Value::fromNumber(101)}); }, "number");
        fails([&]
              { module.executarNativo("scale", CallArguments{{Value::fromNumber(1)}, {{"numero", Value::fromNumber(2)}}}); }, "number");
        fails([&]
              { module.executarNativo("scale", CallArguments{{}, {{"unknown", Value::null()}}}); }, "unknown");
        check(calls == 2, "Callback executou antes de validar argumentos");
        bool aliasReported = false;
        try
        {
            module.executarNativo("escalar", std::vector<Value>{Value::fromString("x")});
        }
        catch (const JLRuntimeError &error)
        {
            aliasReported = error.function == "unit.escalar" && error.parameter == "number";
        }
        check(aliasReported, "Diagnostico perdeu o alias chamado pelo programa");

        ParameterSpec mode("mode", {ValueType::STRING});
        mode.allowedValues = {"text", "json"};
        NativeValidation::parameter(Value::fromString("text"), mode, "unit.enum");
        fails([&]
              { NativeValidation::parameter(Value::fromString("bogus"), mode, "unit.enum"); }, "mode");
        module.definirAliasNativo("another", "scale");
        check(module.especificacao("another") == module.especificacao("scale"), "Alias tardio perdeu schema");
        bool duplicateRejected = false;
        try
        {
            module.definirNativo(spec, [](const auto &)
                                 { return Value::null(); });
        }
        catch (const std::logic_error &)
        {
            duplicateRejected = true;
        }
        check(duplicateRejected, "Registro duplicado foi aceito");
        bool returnRejected = false;
        try
        {
            spec.validateReturn(Value::fromString("wrong"));
        }
        catch (const JLRuntimeError &error)
        {
            returnRejected = error.code == JLErrorCode::INTERNAL;
        }
        check(returnRejected, "Retorno nativo invalido foi aceito");
        FunctionSpec overload;
        overload.name = "arity";
        overload.parameters = {ParameterSpec("first"), ParameterSpec("optional", {ValueType::NUMBER})};
        overload.parameters[1].required = false;
        overload.returns.types = {ValueType::NUMBER};
        overload.omitMissingTrailingParameters = true;
        module.definirNativo(overload, [](const auto &arguments) { return Value::fromNumber(arguments.size()); });
        check(module.executarNativo("arity", std::vector<Value>{Value::null()}).numero == 1,
              "Omitted overload argument was padded instead of omitted");
        check(module.executarNativo("arity", CallArguments{{Value::null()}, {{"optional", Value::fromNumber(2)}}}).numero == 2,
              "Supplied optional named argument was lost");
        fails([&] { module.executarNativo("arity", std::vector<Value>{Value::null(), Value::null()}); }, "optional");

        Module legacy("legacy");
        legacy.definirNativo("function", [](const auto &) { return Value::fromNumber(1); });
        legacy.definirAliasNativo("saved", "function");
        FunctionSpec promoted;
        promoted.name = "function";
        promoted.aliases = {"newAlias"};
        promoted.returns.types = {ValueType::NUMBER};
        legacy.definirNativo(promoted, [](const auto &) { return Value::fromNumber(2); }, true);
        check(legacy.executarNativo("function", std::vector<Value>{}).numero == 2 &&
              legacy.executarNativo("saved", std::vector<Value>{}).numero == 1,
              "Explicit promotion changed a separate legacy alias");
        check(legacy.especificacao("function") == legacy.especificacao("newAlias"), "Promoted aliases lost their schema");
        bool promotionRejected = false;
        try { legacy.definirNativo(promoted, [](const auto &) { return Value::null(); }, true); }
        catch (const std::logic_error &) { promotionRejected = true; }
        check(promotionRejected, "Promotion overwrote an already specified function");
        std::cout << "FUNCTION_SPEC_UNIT_OK\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
