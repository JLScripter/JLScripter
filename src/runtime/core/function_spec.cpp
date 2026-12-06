#include "runtime/core/function_spec.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace
{
    std::string describe(const std::vector<ValueType> &types)
    {
        if (types.empty())
            return "ANY";
        std::string result;
        for (auto type : types)
        {
            if (!result.empty())
                result += " | ";
            result += NativeValidation::typeName(type);
        }
        return result;
    }

    std::string preview(const Value &value)
    {
        // Nunca serialize objetos ciclicos ao diagnosticar um argumento invalido.
        if (value.tipo == ValueType::STRING)
            return "'" + value.texto.substr(0, 256) + "'";
        if (value.tipo == ValueType::NUMBER || value.tipo == ValueType::DURATION ||
            value.tipo == ValueType::BOOLEAN || value.tipo == ValueType::NULL_VALUE)
            return value.toString();
        return "[" + NativeValidation::typeName(value.tipo) + "]";
    }

    bool accepts(const std::vector<ValueType> &types, ValueType received)
    {
        return types.empty() || std::find(types.begin(), types.end(), received) != types.end();
    }
}

ParameterSpec::ParameterSpec(std::string name, std::vector<ValueType> types)
    : name(std::move(name)), types(std::move(types)) {}

ParameterSpec &ParameterSpec::optional(Value value)
{
    required = false;
    defaultValue = std::move(value);
    return *this;
}

std::string NativeValidation::typeName(ValueType type)
{
    switch (type)
    {
    case ValueType::NULL_VALUE:
        return "NULL";
    case ValueType::NUMBER:
        return "NUMBER";
    case ValueType::DURATION:
        return "DURATION";
    case ValueType::STYLE_LENGTH:
        return "STYLE_LENGTH";
    case ValueType::COLOR:
        return "COLOR";
    case ValueType::STRING:
        return "STRING";
    case ValueType::BOOLEAN:
        return "BOOLEAN";
    case ValueType::VOID:
        return "VOID";
    case ValueType::LISTA:
        return "LIST";
    case ValueType::OBJECT:
        return "OBJECT";
    case ValueType::FUNCTION:
        return "FUNCTION";
    case ValueType::MODULE:
        return "MODULE";
    case ValueType::NATIVE_OBJECT:
        return "NATIVE_OBJECT";
    case ValueType::BYTES:
        return "BYTES";
    }
    return "UNKNOWN";
}

void NativeValidation::count(std::size_t received, std::size_t minimum,
                             std::size_t maximum, const std::string &function)
{
    if (received < minimum || received > maximum)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             function + "() espera de " + std::to_string(minimum) + " a " +
                                 std::to_string(maximum) + " argumento(s).",
                             function, "arguments",
                             std::to_string(minimum) + ".." + std::to_string(maximum), std::to_string(received));
}

void NativeValidation::parameter(const Value &value, const ParameterSpec &spec,
                                 const std::string &function)
{
    auto fail = [&](const std::string &expected, const std::string &message)
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, message, function, spec.name,
                             expected, typeName(value.tipo), preview(value),
                             "Confira o tipo e os valores aceitos pelo parametro.");
    };
    if (!accepts(spec.types, value.tipo))
        fail(describe(spec.types), "Parametro '" + spec.name + "' invalido em " + function + "().");
    if (spec.minimum || spec.maximum)
    {
        if (value.tipo != ValueType::NUMBER && value.tipo != ValueType::DURATION)
            fail("NUMBER | DURATION", "O parametro limitado deve ser numerico.");
        const double number = value.tipo == ValueType::DURATION
                                  ? static_cast<double>(value.duracaoMs)
                                  : value.numero;
        if (!std::isfinite(number) || (spec.minimum && number < *spec.minimum) ||
            (spec.maximum && number > *spec.maximum))
            fail("range " + (spec.minimum ? std::to_string(*spec.minimum) : "-inf") + ".." +
                     (spec.maximum ? std::to_string(*spec.maximum) : "inf"),
                 "Parametro '" + spec.name + "' fora do intervalo em " + function + "().");
    }
    if (!spec.allowedValues.empty() && (value.tipo != ValueType::STRING ||
                                        std::find(spec.allowedValues.begin(), spec.allowedValues.end(), value.texto) == spec.allowedValues.end()))
    {
        std::string expected;
        for (const auto &entry : spec.allowedValues)
        {
            if (!expected.empty())
                expected += " | ";
            expected += entry;
        }
        fail(expected, "Valor nao permitido para '" + spec.name + "' em " + function + "().");
    }
}

void FunctionSpec::validateDefinition() const
{
    if (name.empty())
        throw std::logic_error("FunctionSpec exige nome.");
    std::unordered_set<std::string> names;
    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const auto &parameter = parameters[i];
        if (parameter.name.empty() || !names.insert(parameter.name).second ||
            (parameter.position && *parameter.position != i))
            throw std::logic_error("ParameterSpec com nome/posicao invalida em " + name);
        for (const auto &alias : parameter.aliases)
            if (alias.empty() || !names.insert(alias).second)
                throw std::logic_error("Alias de parametro duplicado em " + name);
        if (parameter.minimum && parameter.maximum && *parameter.minimum > *parameter.maximum)
            throw std::logic_error("Intervalo de parametro invalido em " + name);
        if (parameter.required && parameter.defaultValue)
            throw std::logic_error("Parametro obrigatorio nao pode declarar valor padrao em " + name);
        if (parameter.defaultValue)
            NativeValidation::parameter(*parameter.defaultValue, parameter, name);
    }
}

std::vector<Value> FunctionSpec::bind(const CallArguments &arguments, const std::string &calledName) const
{
    const std::string &function = !calledName.empty() ? calledName : qualifiedName.empty() ? name : qualifiedName;
    NativeValidation::count(arguments.positional.size() + arguments.named.size(), 0, parameters.size(), function);
    std::vector<Value> result(parameters.size());
    std::vector<bool> supplied(parameters.size(), false);
    for (std::size_t i = 0; i < arguments.positional.size(); ++i)
    {
        result[i] = arguments.positional[i];
        supplied[i] = true;
    }
    for (const auto &[name, value] : arguments.named)
    {
        auto found = std::find_if(parameters.begin(), parameters.end(), [&](const ParameterSpec &spec)
                                  { return spec.name == name || std::find(spec.aliases.begin(), spec.aliases.end(), name) != spec.aliases.end(); });
        if (found == parameters.end())
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento desconhecido: '" + name + "'.", function, name);
        const std::size_t index = static_cast<std::size_t>(found - parameters.begin());
        if (supplied[index])
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento informado duas vezes: '" + name + "'.", function, found->name);
        result[index] = value;
        supplied[index] = true;
    }
    std::size_t boundSize = parameters.size();
    if (omitMissingTrailingParameters)
        while (boundSize && !supplied[boundSize - 1] && !parameters[boundSize - 1].required &&
               !parameters[boundSize - 1].defaultValue)
            --boundSize;
    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const auto &spec = parameters[i];
        if (!supplied[i])
        {
            if (spec.required)
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento obrigatorio ausente: '" + spec.name + "'.",
                                     function, spec.name, describe(spec.types), "MISSING");
            result[i] = spec.defaultValue.value_or(Value::null());
        }
        if (i < boundSize)
            NativeValidation::parameter(result[i], spec, function);
    }
    result.resize(boundSize);
    return result;
}

void FunctionSpec::validateReturn(const Value &value, const std::string &calledName) const
{
    if (!accepts(returns.types, value.tipo))
        throw JLRuntimeError(JLErrorCode::INTERNAL, "Retorno nativo viola o contrato declarado.",
                             !calledName.empty() ? calledName : qualifiedName.empty() ? name : qualifiedName, "return",
                             describe(returns.types), NativeValidation::typeName(value.tipo));
}
