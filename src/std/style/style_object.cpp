#include "std/style/style_object.hpp"

#include "runtime/core/object.hpp"

#include <stdexcept>

StyleObject::StyleObject(Kind kindReceived, std::vector<std::string> orderReceived,
                         std::unordered_map<std::string, Value> propertiesReceived,
                         std::shared_ptr<const StyleMetadata> metadataReceived)
    : NativeObject(kindReceived == Kind::Style ? "style" : "style-theme"),
      objectKind(kindReceived), propertyOrder(std::move(orderReceived)),
      propertyValues(std::move(propertiesReceived)), presentationMetadata(std::move(metadataReceived)) {}

StyleObject::Kind StyleObject::kind() const { return objectKind; }
const std::vector<std::string> &StyleObject::order() const { return propertyOrder; }
const std::unordered_map<std::string, Value> &StyleObject::properties() const { return propertyValues; }
std::shared_ptr<const StyleMetadata> StyleObject::metadata() const { return presentationMetadata; }
bool StyleObject::possuiPropriedade(const std::string &name) const { return propertyValues.count(name) != 0; }

Value StyleObject::obterPropriedade(const std::string &name) const
{
    const auto found = propertyValues.find(name);
    if (found == propertyValues.end())
        return NativeObject::obterPropriedade(name);
    return found->second;
}

bool StyleObject::possuiMetodo(const std::string &name) const
{
    return name == "tem" || name == "has" || name == "obter" || name == "get" ||
           name == "objeto" || name == "toObject";
}

Value StyleObject::executarMetodo(const std::string &name, const std::vector<Value> &arguments)
{
    if (name == "objeto" || name == "toObject")
    {
        if (!arguments.empty())
            throw std::runtime_error("ArgumentError: style.objeto() não recebe argumentos.");
        auto *result = new Object();
        for (const std::string &key : propertyOrder)
            result->definir(key, propertyValues.at(key));
        return Value::fromObject(result);
    }
    if (arguments.size() != 1 || arguments[0].tipo != ValueType::STRING)
        throw std::runtime_error("ArgumentError: o método de style exige o nome textual da propriedade.");
    const auto found = propertyValues.find(arguments[0].texto);
    if (name == "tem" || name == "has")
        return Value::fromBoolean(found != propertyValues.end());
    return found == propertyValues.end() ? Value::null() : found->second;
}

std::string StyleObject::representar() const
{
    std::string result = objectKind == Kind::Style ? "style { " : "tema { ";
    for (std::size_t i = 0; i < propertyOrder.size(); ++i)
    {
        if (i != 0)
            result += ", ";
        const std::string &key = propertyOrder[i];
        result += key + ": " + propertyValues.at(key).toString();
    }
    return result + " }";
}

std::string StyleObject::paraJson() const
{
    Object object;
    for (const std::string &key : propertyOrder)
        object.definir(key, propertyValues.at(key));
    return Value::fromObject(&object).toJson();
}
