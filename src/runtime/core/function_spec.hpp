#pragma once

#include "runtime/core/call_arguments.hpp"
#include <optional>
#include <string>
#include <vector>

struct ParameterSpec
{
    std::string name;
    std::vector<ValueType> types; // vazio = ANY, sem conversao implicita
    std::vector<std::string> aliases;
    std::optional<std::size_t> position;
    bool required = true;
    std::optional<Value> defaultValue;
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::vector<std::string> allowedValues;
    std::string documentation;

    ParameterSpec(std::string name, std::vector<ValueType> types = {});
    ParameterSpec &optional(Value value = Value::null());
};

struct ReturnSpec
{
    std::vector<ValueType> types;
    std::string documentation;
};

struct FunctionSpec
{
    std::string name;
    std::vector<std::string> aliases;
    std::vector<ParameterSpec> parameters;
    ReturnSpec returns;
    std::string documentation;
    std::vector<std::string> languages{"pt-BR", "en"};
    std::string qualifiedName;
    // Opt-in for overloads whose handler distinguishes omitted trailing values
    // from explicit null. Existing specifications retain padded defaults.
    bool omitMissingTrailingParameters = false;

    void validateDefinition() const;
    std::vector<Value> bind(const CallArguments &arguments, const std::string &calledName = {}) const;
    void validateReturn(const Value &value, const std::string &calledName = {}) const;
};

namespace NativeValidation
{
    std::string typeName(ValueType type);
    void count(std::size_t received, std::size_t minimum, std::size_t maximum,
               const std::string &function);
    void parameter(const Value &value, const ParameterSpec &spec, const std::string &function);
}
