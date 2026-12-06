#include "std/style/style_metadata.hpp"

#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_schema.hpp"
#include "std/style/style_effect_registry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

StyleMetadata::StyleMetadata(std::vector<std::string> order, Properties properties,
                             Contexts contexts, std::vector<StyleEffectMetadata> effects)
    : propertyOrder(std::move(order)), propertyValues(std::move(properties)),
      contextValues(std::move(contexts)), effectValues(std::move(effects))
{
}

bool StyleMetadata::empty() const
{
    return propertyValues.empty() && contextValues.empty() && effectValues.empty();
}

std::vector<StyleEffectMetadata> StyleMetadata::allEffects() const
{
    auto result = effectValues;
    for (const auto &context : contextValues)
        if (context.second)
        {
            auto nested = context.second->allEffects();
            result.insert(result.end(), nested.begin(), nested.end());
        }
    return result;
}

StyleMetadata::Ptr StyleMetadata::forContext(const std::string &context) const
{
    const auto found = contextValues.find(context);
    return found == contextValues.end() ? nullptr : found->second;
}

StyleMetadata::Ptr StyleMetadata::merged(const StyleMetadata &overrides) const
{
    auto order = propertyOrder;
    auto properties = propertyValues;
    for (const auto &name : overrides.propertyOrder)
    {
        if (!properties.count(name)) order.push_back(name);
        properties[name] = overrides.propertyValues.at(name);
    }
    auto contexts = contextValues;
    for (const auto &entry : overrides.contextValues)
    {
        const auto existing = contexts.find(entry.first);
        if (existing != contexts.end() && existing->second && entry.second)
            contexts[entry.first] = existing->second->merged(*entry.second);
        else
            contexts[entry.first] = entry.second;
    }
    auto effects = effectValues;
    if (!overrides.effectValues.empty()) effects = overrides.effectValues;
    return std::make_shared<StyleMetadata>(std::move(order), std::move(properties),
                                           std::move(contexts), std::move(effects));
}

std::shared_ptr<Object> StyleMetadata::toObject() const
{
    auto result = std::make_shared<Object>();
    for (const auto &name : propertyOrder)
    {
        const auto found = propertyValues.find(name);
        if (found != propertyValues.end()) result->definir(name, found->second);
    }
    for (const auto &entry : contextValues)
        if (entry.second) result->definir(entry.first, Value::fromOwnedObject(entry.second->toObject()));
    if (!effectValues.empty())
    {
        auto effectList = std::make_shared<List>();
        for (const auto &effect : effectValues)
        {
            auto effectObject = std::make_shared<Object>();
            effectObject->definir("nome", Value::fromString(effect.name));
            auto options = std::make_shared<Object>();
            for (const auto &option : effect.options) options->definir(option.first, option.second);
            effectObject->definir("opcoes", Value::fromOwnedObject(std::move(options)));
            effectList->valores.push_back(Value::fromOwnedObject(std::move(effectObject)));
        }
        result->definir("efeitos", Value::fromOwnedLista(std::move(effectList)));
    }
    return result;
}

std::shared_ptr<StyleObject> StyleMetadata::toUIStyle() const
{
    auto order = propertyOrder;
    auto values = propertyValues;
    if (const auto ui = forContext("ui"))
    {
        for (const auto &name : ui->order())
        {
            if (!values.count(name)) order.push_back(name);
            values[name] = ui->properties().at(name);
        }
    }
    // V2's UI renderer consumes normalized spacing sides. Keep that adapter
    // here so metadata remains the shared source instead of introducing a UI
    // specific style parser.
    for (const auto &name : {std::string("margem"), std::string("padding")})
    {
        const auto found = values.find(name);
        if (found == values.end()) continue;
        std::vector<Value> parts;
        if (found->second.tipo == ValueType::LISTA && found->second.lista)
            parts = found->second.lista->valores;
        else
            parts.push_back(found->second);
        if (parts.empty()) continue;
        const auto sides = StyleSchema::spacingSides(name);
        const Value top = parts[0];
        const Value right = parts.size() > 1 ? parts[1] : top;
        const Value bottom = parts.size() > 2 ? parts[2] : top;
        const Value left = parts.size() > 3 ? parts[3] : right;
        const std::array<Value, 4> sideValues{top, right, bottom, left};
        for (std::size_t i = 0; i < sides.size(); ++i)
        {
            if (!values.count(sides[i])) order.push_back(sides[i]);
            values[sides[i]] = sideValues[i];
        }
    }
    for (const auto &state : {std::string("hover"), std::string("focus"), std::string("active")})
    {
        if (const auto child = forContext(state))
        {
            auto childStyle = child->toUIStyle();
            if (!values.count(state)) order.push_back(state);
            values[state] = Value::fromNative(std::move(childStyle));
        }
    }
    return std::make_shared<StyleObject>(StyleObject::Kind::Style, std::move(order), std::move(values),
                                         std::make_shared<StyleMetadata>(*this));
}

StyleMetadata::Ptr StyleMetadata::fromObject(const Object *source)
{
    if (!source) throw std::runtime_error("StyleValueError: esperado objeto de propriedades.");
    std::vector<std::string> order;
    Properties properties;
    Contexts contexts;
    std::vector<StyleEffectMetadata> effects;
    std::unordered_map<std::string, Value> effectOptions;
    std::string effectName;
    std::optional<StyleEffectRegistry::Definition> effectDefinition;
    for (const auto &name : source->ordem())
    {
        const auto property = source->itens().find(name);
        if (property == source->itens().end())
            throw std::runtime_error("StyleValueError: propriedade ausente durante a leitura de metadata: '" + name + "'.");
        const Value value = property->second;
        if (name == "terminal" || name == "jlshell" || name == "ui" || name == "hover" ||
            name == "focus" || name == "foco" || name == "active" || name == "ativo")
        {
            if (value.tipo != ValueType::OBJECT || !value.objeto)
                throw std::runtime_error("StyleValueError: contexto '" + name + "' exige um objeto.");
            std::string canonical = name == "jlshell" ? "terminal" : name;
            if (canonical == "focus" || canonical == "foco") canonical = "focus";
            if (canonical == "active" || canonical == "ativo") canonical = "active";
            auto nested = fromObject(value.objeto);
            if (canonical == "terminal")
            {
                for (const auto &property : nested->order())
                {
                    const auto schema = StyleSchema::resolve(property);
                    if (!StyleSchema::supportsContext(schema, "terminal"))
                        throw std::runtime_error("StylePropertyContextError: propriedade '" + property + "' não é válida no contexto terminal.");
                }
                if (!nested->contexts().empty() || !nested->effects().empty())
                    throw std::runtime_error("StylePropertyContextError: o contexto terminal não pode conter contextos de UI ou efeitos declarativos.");
            }
            contexts[canonical] = std::move(nested);
            continue;
        }
        if (name == "efeito" || name == "effect")
        {
            if (value.tipo != ValueType::STRING)
                throw std::runtime_error("StyleValueError: 'efeito/effect' exige texto.");
            effectDefinition = StyleEffectRegistry::resolve(value.texto);
            if (!effectDefinition)
                throw std::runtime_error("StyleEffectError: efeito desconhecido '" + value.texto + "'.");
            effectName = effectDefinition->name;
            continue;
        }
        if (name == "duracao" || name == "duration" || name == "delay" || name == "repetir" || name == "repeat")
        {
            if (value.tipo != ValueType::NUMBER && value.tipo != ValueType::DURATION)
                throw std::runtime_error("StyleEffectError: '" + name + "' exige número ou duração.");
            if (value.tipo == ValueType::NUMBER && (!std::isfinite(value.numero) || value.numero < 0))
                throw std::runtime_error("StyleEffectError: '" + name + "' não pode ser negativo.");
            if (value.tipo == ValueType::DURATION && value.duracaoMs < 0)
                throw std::runtime_error("StyleEffectError: '" + name + "' não pode ser negativo.");
            if ((name == "repetir" || name == "repeat") &&
                (value.tipo != ValueType::NUMBER || std::floor(value.numero) != value.numero))
                throw std::runtime_error("StyleEffectError: 'repetir/repeat' exige um número inteiro não negativo.");
            effectOptions[name == "duration" ? "duracao" : name == "repeat" ? "repetir" : name] = value;
            continue;
        }
        const auto schema = StyleSchema::resolve(name);
        StyleSchema::validate(schema, value);
        Value normalized = value;
        if (schema.kind == StyleSchema::Kind::State && value.tipo == ValueType::OBJECT && value.objeto)
            normalized = Value::fromNative(fromObject(value.objeto)->toUIStyle());
        if (!properties.count(schema.canonical)) order.push_back(schema.canonical);
        properties[schema.canonical] = std::move(normalized);
    }
    if (!effectName.empty())
    {
        for (const auto &option : effectOptions)
            if (std::find(effectDefinition->arguments.begin(), effectDefinition->arguments.end(), option.first) == effectDefinition->arguments.end())
                throw std::runtime_error("StyleEffectError: opção '" + option.first + "' não é suportada pelo efeito '" + effectName + "'.");
        effects.push_back({std::move(effectName), std::move(effectOptions)});
    }
    else if (!effectOptions.empty()) throw std::runtime_error("StyleEffectError: configure duração/delay/repetir depois de declarar efeito.");
    return std::make_shared<StyleMetadata>(std::move(order), std::move(properties), std::move(contexts), std::move(effects));
}

Value applyStyleMetadata(Value value, StyleMetadata::Ptr metadata)
{
    if (!metadata || metadata->empty())
        throw std::runtime_error("StyleValueError: não há propriedades de apresentação para aplicar.");
    value.style = value.style ? value.style->merged(*metadata) : std::move(metadata);
    return value;
}

StyleMetadata::Ptr StyleMetadata::fromStyleObject(const StyleObject &source)
{
    if (source.metadata()) return source.metadata();
    std::vector<std::string> order;
    Properties properties;
    Contexts contexts;
    for (const auto &name : source.order())
    {
        const auto found = source.properties().find(name);
        if (found == source.properties().end()) continue;
        if ((name == "hover" || name == "foco" || name == "focus" || name == "ativo" || name == "active") &&
            found->second.tipo == ValueType::NATIVE_OBJECT && found->second.nativo)
        {
            const auto nested = std::dynamic_pointer_cast<StyleObject>(found->second.nativo);
            if (nested && nested->kind() == StyleObject::Kind::Style)
            {
                const std::string context = name == "foco" || name == "focus" ? "focus" : "active";
                contexts[name == "hover" ? "hover" : context] = fromStyleObject(*nested);
                continue;
            }
        }
        if (!properties.count(name)) order.push_back(name);
        properties[name] = found->second;
    }
    return std::make_shared<StyleMetadata>(std::move(order), std::move(properties), std::move(contexts));
}
