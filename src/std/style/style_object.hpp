#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <string>
#include <unordered_map>
#include <vector>

class Object;
class StyleMetadata;

class StyleObject final : public NativeObject
{
public:
    enum class Kind
    {
        Style,
        Theme
    };

    StyleObject(Kind kind, std::vector<std::string> order,
                std::unordered_map<std::string, Value> properties,
                std::shared_ptr<const StyleMetadata> metadata = nullptr);

    Kind kind() const;
    const std::vector<std::string> &order() const;
    const std::unordered_map<std::string, Value> &properties() const;
    std::shared_ptr<const StyleMetadata> metadata() const;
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
    std::shared_ptr<const StyleMetadata> presentationMetadata;
};
