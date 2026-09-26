#pragma once

#include "../../runtime/native_object.hpp"
#include "../../runtime/value.hpp"

#include <string>
#include <unordered_map>
#include <vector>

class Object;

class StyleObject final : public NativeObject
{
public:
    enum class Kind { Style, Theme };

    StyleObject(Kind kind, std::vector<std::string> order,
                std::unordered_map<std::string, Value> properties);

    Kind kind() const;
    const std::vector<std::string> &order() const;
    const std::unordered_map<std::string, Value> &properties() const;
    bool possuiPropriedade(const std::string &name) const override;
    Value obterPropriedade(const std::string &name) const override;
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &arguments) override;
    std::string representar() const override;
    std::string paraJson() const override;

private:
    Kind objectKind;
    std::vector<std::string> propertyOrder;
    std::unordered_map<std::string, Value> propertyValues;
};
