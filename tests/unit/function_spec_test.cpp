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
        std::cout << "FUNCTION_SPEC_UNIT_OK\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
