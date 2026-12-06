#include "runtime/interpreter/interpreter.hpp"
#include "std/style/style_object.hpp"
#include "std/ui/ui_element.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/style/style_sheet.hpp"
#include "std/style/style_module.hpp"
#include "runtime/core/function.hpp"
#include "runtime/concurrency/async_value.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>

Value Interpreter::visitarStyleLength(StyleLengthNode *node)
{
    const Value amount = visitar(node->quantidade);
    if (amount.tipo != ValueType::NUMBER || !std::isfinite(amount.numero))
        throw std::runtime_error("StyleUnitError: a medida exige um número finito.");
    StyleUnit unit;
    if (!styleUnit(node->unidade, unit))
        throw std::runtime_error("StyleUnitError: unidade desconhecida '" + node->unidade + "'.");
    return Value::fromStyleLength(amount.numero, unit);
}

Value Interpreter::visitarUIElement(UIElementNode *node)
{
    const auto &definition = UIElements::require(node->elementType);
    std::vector<std::shared_ptr<UIElement>> children;
    for (auto *child : node->children)
        children.push_back(std::static_pointer_cast<UIElement>(visitarUIElement(child).nativo));
    std::string content;
    std::shared_ptr<const StyleMetadata> contentStyle;
    if (node->value)
    {
        const auto value = visitar(node->value);
        if (value.tipo != ValueType::STRING)
            throw std::runtime_error("UIElementError: conteudo de '" + node->elementType + "' exige texto.");
        content = value.texto;
        contentStyle = value.style;
    }
    std::unordered_map<std::string, Value> attributes;
    std::unordered_map<std::string, std::function<void(const Value &)>> events;
    for (const auto &item : node->attributes)
    {
        const auto name = UIElements::attributeName(item.name);
        const auto kind = UIElements::attribute(node->elementType, name);
        Value value = visitar(item.value);
        const bool valid = UIElements::validAttributeValue(kind, value);
        if (kind == UIElements::AttributeKind::Event && valid)
        {
            if (value.funcao->getParametros().size() > 1)
                throw std::runtime_error("UIAttributeError: handler '" + name + "' recebe zero ou um evento.");
            // Retain the closure and invoke it on this interpreter's owner thread.
            events[name] = [this, handler = value](const Value &event)
            {
                const auto result = handler.funcao->getParametros().empty()
                    ? executarFunctionValue(handler.funcao, std::vector<Value>{})
                    : executarFunctionValue(handler.funcao, std::vector<Value>{event});
                if (result.tipo == ValueType::NATIVE_OBJECT)
                    if (const auto pending = std::dynamic_pointer_cast<AsyncValue>(result.nativo))
                        asyncContext->await(pending);
            };
        }
        if (!valid)
            throw std::runtime_error("UIAttributeError: valor de tipo invalido em '" + name + "' de " + node->elementType + ".");
        if (name == "id" && value.texto.empty())
            throw std::runtime_error("UIIdError: id nao pode ser vazio.");
        if (name == "type" && node->elementType == "input")
            value = Value::fromString(UIElements::inputType(value.texto));
        if (name == "src" && (node->elementType == "img" || node->elementType == "image") && !sourceStack.empty())
        {
            const auto path = std::filesystem::u8path(value.texto);
            if (path.is_relative())
                value = Value::fromString((sourceStack.back().parent_path() / path).lexically_normal().u8string());
        }
        if (kind != UIElements::AttributeKind::Event)
            attributes.emplace(name, value);
    }
    if (content.empty() && definition.allowsText)
    {
        const auto label = std::find_if(children.begin(), children.end(), [](const auto &child)
                                        { return child->elementType == "text" && child->attributes.empty() && child->events.empty() && child->children.empty(); });
        if (label != children.end() && definition.renderer != UIElements::Renderer::Container)
        {
            content = (*label)->text;
            children.erase(label);
        }
    }
    if (!content.empty() && definition.renderer == UIElements::Renderer::Container)
    {
        children.insert(children.begin(), std::make_shared<UIElement>("text", content,
                                                                      std::unordered_map<std::string, Value>{}, std::vector<std::shared_ptr<UIElement>>{}));
        content.clear();
    }
    auto element = std::make_shared<UIElement>(node->elementType, content, std::move(attributes), std::move(children), std::move(contentStyle));
    element->events = std::move(events);
    if (node->elementType == "root")
    {
        element->service = [this] {
            asyncContext->pump();
            tempoRuntime.esperar(0);
        };
        if (!sourceStack.empty())
            element->sourceDirectory = sourceStack.back().parent_path().u8string();
        std::unordered_set<std::string> ids;
        const auto validate = [&](const auto &self, const std::shared_ptr<UIElement> &current) -> void
        {
            const auto id = current->attributes.find("id");
            if (id != current->attributes.end() && !ids.insert(id->second.texto).second)
                throw std::runtime_error("UIIdError: o id '" + id->second.texto + "' ja esta sendo usado por outro elemento.");
            for (const auto &child : current->children)
                self(self, child);
        };
        validate(validate, element);
    }
    return Value::fromNative(element);
}

Value Interpreter::visitarStyleSheet(StyleSheetNode *node)
{
    std::vector<StyleSheet::Rule> rules;
    for (const auto &rule : node->rules)
    {
        const auto value = visitarObject(rule.declarations);
        auto kind = StyleSheet::Selector::Element;
        if (rule.kind == StyleSheetNode::SelectorKind::Class)
            kind = StyleSheet::Selector::Class;
        if (rule.kind == StyleSheetNode::SelectorKind::Id)
            kind = StyleSheet::Selector::Id;
        rules.push_back({kind, rule.name, StyleModule::criarEstilo(value.objeto), rule.pseudo});
    }
    return Value::fromNative(std::make_shared<StyleSheet>(std::move(rules)));
}
