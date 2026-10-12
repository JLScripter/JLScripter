#include "runtime/interpreter/interpreter.hpp"
#include "std/style/style_object.hpp"
#include "std/ui/ui_element.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>

Value Interpreter::visitarStyleLength(StyleLengthNode *node)
{
    const Value amount = visitar(node->quantidade);
    if (amount.tipo != ValueType::NUMBER || !std::isfinite(amount.numero))
        throw std::runtime_error("StyleUnitError: a medida exige um número finito.");
    static const std::unordered_map<std::string, StyleUnit> units = {
        {"px", StyleUnit::PX}, {"%", StyleUnit::PERCENT}, {"vh", StyleUnit::VH}, {"vw", StyleUnit::VW}, {"rem", StyleUnit::REM}, {"em", StyleUnit::EM}};
    const auto found = units.find(node->unidade);
    if (found == units.end())
        throw std::runtime_error("StyleUnitError: unidade desconhecida '" + node->unidade + "'.");
    return Value::fromStyleLength(amount.numero, found->second);
}

Value Interpreter::visitarUIElement(UIElementNode *node)
{
    std::vector<std::shared_ptr<UIElement>> children;
    for (UIElementNode *child : node->children)
    {
        const Value item = visitarUIElement(child);
        children.push_back(std::static_pointer_cast<UIElement>(item.nativo));
    }
    std::string content;
    if (node->value)
    {
        const Value value = visitar(node->value);
        if (value.tipo != ValueType::STRING)
            throw std::runtime_error("UIElementError: text e button exigem texto.");
        content = value.texto;
    }
    static const std::unordered_set<std::string> textLeafTypes = {
        "button", "h1", "h2", "h3", "h4", "h5", "h6", "p", "span", "label",
        "small", "strong", "b", "em", "i", "u", "mark", "del", "ins", "sub", "sup",
        "blockquote", "pre", "code", "kbd", "samp", "link", "a", "figcaption", "li",
        "dt", "dd", "legend", "output", "summary", "caption", "th", "td", "badge"};
    if (textLeafTypes.count(node->elementType) && content.empty())
    {
        const auto label = std::find_if(children.begin(), children.end(), [](const auto &child)
                                        { return child && child->elementType == "text"; });
        if (label != children.end())
        {
            content = (*label)->text;
            children.erase(label);
        }
    }
    static const std::unordered_map<std::string, std::string> aliases = {
        {"classe", "class"}, {"desabilitado", "disabled"}, {"obrigatorio", "required"}, {"somenteLeitura", "readonly"}, {"selecionado", "selected"}, {"oculto", "hidden"}, {"multiplo", "multiple"}, {"focoAutomatico", "autofocus"}, {"tipo", "type"}, {"marcado", "checked"}, {"espacoReservado", "placeholder"}, {"estilo", "style"}, {"aberto", "open"}, {"valor", "value"}, {"minimo", "min"}, {"maximo", "max"}, {"rotuloAcessivel", "ariaLabel"}, {"descricaoAcessivel", "ariaDescription"}, {"indiceTab", "tabIndex"}};
    static const std::unordered_set<std::string> booleanAttributes = {
        "disabled", "required", "readonly", "selected", "hidden", "multiple", "autofocus", "checked", "open"};
    const auto attributeAllowed = [&](const std::string &name)
    {
        const std::string &type = node->elementType;
        if (name == "class" || name == "id" || name == "style" || name == "hidden" || name == "role" ||
            name == "ariaLabel" || name == "ariaDescription" || name == "tabIndex" || name == "title")
            return true;
        if (name == "disabled")
            return type == "input" || type == "textarea" || type == "select" || type == "button" || type == "checkbox" || type == "radio" || type == "switch";
        if (name == "required" || name == "readonly")
            return type == "input" || type == "textarea" || type == "select";
        if (name == "selected")
            return type == "option";
        if (name == "checked")
            return type == "checkbox" || type == "radio" || type == "switch";
        if (name == "multiple")
            return type == "input" || type == "select";
        if (name == "autofocus")
            return type == "input" || type == "textarea" || type == "select" || type == "button" || type == "checkbox" || type == "radio" || type == "switch";
        if (name == "type")
            return type == "input" || type == "button";
        if (name == "placeholder")
            return type == "input" || type == "textarea";
        if (name == "open")
            return type == "details" || type == "dialog";
        if (name == "href" || name == "target" || name == "rel")
            return type == "link" || type == "a";
        if (name == "value" || name == "min" || name == "max")
            return type == "input" || type == "option" || type == "progress" || type == "meter";
        return false;
    };
    std::unordered_map<std::string, Value> attributes;
    for (const auto &attribute : node->attributes)
    {
        const auto alias = aliases.find(attribute.name);
        const std::string name = alias == aliases.end() ? attribute.name : alias->second;
        if (name != "class" && name != "id" && name != "style" && name != "type" && name != "placeholder" &&
            name != "role" && name != "ariaLabel" && name != "ariaDescription" && name != "tabIndex" && name != "title" &&
            name != "href" && name != "target" && name != "rel" && name != "value" && name != "min" && name != "max" &&
            !booleanAttributes.count(name))
            throw std::runtime_error("UIAttributeError: atributo desconhecido '" + attribute.name + "'.");
        if (!attributeAllowed(name))
            throw std::runtime_error("UIAttributeError: o atributo '" + name + "' não é compatível com " + node->elementType + ".");
        const Value value = visitar(attribute.value);
        if (booleanAttributes.count(name) && value.tipo != ValueType::BOOLEAN)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige booleano.");
        if ((name == "class" || name == "id" || name == "type" || name == "placeholder" || name == "role" ||
             name == "ariaLabel" || name == "ariaDescription" || name == "title" || name == "href" || name == "target" || name == "rel") &&
            value.tipo != ValueType::STRING)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige texto.");
        if ((name == "tabIndex" || name == "value" || name == "min" || name == "max") && value.tipo != ValueType::NUMBER && value.tipo != ValueType::STRING)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige número ou texto.");
        if (name == "style" &&
            (value.tipo != ValueType::NATIVE_OBJECT ||
             !std::dynamic_pointer_cast<StyleObject>(value.nativo)))
            throw std::runtime_error("UIAttributeError: 'style/estilo' exige um objeto criado por style({...}).");
        attributes[name] = value;
    }
    const auto onlyChildren = [&](std::initializer_list<const char *> allowed)
    {
        for (const auto &child : children)
        {
            bool valid = false;
            for (const char *type : allowed)
                if (child->elementType == type)
                {
                    valid = true;
                    break;
                }
            if (!valid)
                throw std::runtime_error("UIElementError: '" + child->elementType + "' não pode ser filho de " + node->elementType + ".");
        }
    };
    if (node->elementType == "table")
        onlyChildren({"caption", "colgroup", "thead", "tbody", "tfoot", "tr"});
    else if (node->elementType == "thead" || node->elementType == "tbody" || node->elementType == "tfoot")
        onlyChildren({"tr"});
    else if (node->elementType == "tr")
        onlyChildren({"th", "td"});
    else if (node->elementType == "ul" || node->elementType == "ol")
        onlyChildren({"li"});
    else if (node->elementType == "select")
        onlyChildren({"option", "optgroup"});
    else if (node->elementType == "optgroup")
        onlyChildren({"option"});
    if ((node->elementType == "input" || node->elementType == "textarea" || node->elementType == "checkbox" || node->elementType == "radio" ||
         node->elementType == "switch" || node->elementType == "br" || node->elementType == "hr" || node->elementType == "separator" ||
         node->elementType == "progress" || node->elementType == "meter") &&
        !children.empty())
        throw std::runtime_error("UIElementError: '" + node->elementType + "' não aceita elementos filhos.");
    return Value::fromNative(std::make_shared<UIElement>(node->elementType, std::move(content), std::move(attributes), std::move(children)));
}
