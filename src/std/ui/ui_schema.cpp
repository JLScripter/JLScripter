#include "std/ui/ui_schema.hpp"
#include "runtime/core/value.hpp"
#include "std/style/style_object.hpp"
#include <cmath>

#include <algorithm>
#include <map>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace {
    std::unordered_set < std::string > words(const std::string & text) {
        std::istringstream input(text);
        std::unordered_set < std::string > result;
        for (std::string item; input >> item;)
        result.insert(item);
        return result;
    }
    using Renderer = UIElements::Renderer;
    using Kind = UIElements::AttributeKind;
    bool oneEditApart(const std::string & left, const std::string & right) {
        if (left.size() + 1 < right.size() || right.size() + 1 < left.size())
        return false;
        size_t i = 0;
        while (i < left.size() && i < right.size() && left[i] == right[i])
        ++i;
        if (left.size() == right.size())
        return left.substr(std::min(i + 1, left.size())) == right.substr(std::min(i + 1,
            right.size()));
        if (left.size() < right.size())
        return left.substr(i) == right.substr(i + 1);
        return left.substr(i + 1) == right.substr(i);
    }
    const std::map < std::string,
    UIElements::Definition > & definitions() {
        static const auto result = [] {
            std::map < std::string,
            UIElements::Definition > out;
            const auto add = [&](const std::string & names, const char * category, bool text,
                bool children, bool empty, Renderer renderer) {
                for (const auto & name: words(names))
                out.emplace(name, UIElements::Definition {
                    name,
                    category,
                    text,
                    children,
                    empty,
                    renderer,
                    {
                    }
                });
        };
        add("root html body main header footer nav section article aside address search hgroup div figure form fieldset card row column stack tooltip details dialog map picture",
            
            "container", true, true, false, Renderer::Container);
        add("h1 h2 h3 h4 h5 h6 p text span small strong b em i u mark s del ins sub sup abbr cite q dfn data time var code pre kbd samp blockquote bdi bdo a link label figcaption legend output summary caption badge loading",
            
            "text", true, true, false, Renderer::Text);
        add("ul ol menu dl table colgroup thead tbody tfoot tr", "container", false, true, false,
            Renderer::Container);
        add("li dt dd th td", "text", true, true, false, Renderer::Container);
        add("button", "control", true, true, false, Renderer::Button);
        add("textarea", "control", true, false, false, Renderer::Edit);
        add("input", "control", false, false, true, Renderer::Edit);
        add("checkbox radio switch", "control", true, false, false, Renderer::Choice);
        add("select", "control", false, true, false, Renderer::Select);
        add("option optgroup", "control", true, true, false, Renderer::Metadata);
        add("datalist", "control", false, true, false, Renderer::Unsupported);
        add("progress meter", "control", false, false, false, Renderer::Progress);
        add("br wbr hr separator", "void", false, false, true, Renderer::Separator);
        add("img", "media", false, false, true, Renderer::Image);
        add("source track col area", "metadata", false, false, true, Renderer::Metadata);
        add("audio video canvas iframe object template slot", "media", false, true, false,
            Renderer::Unsupported);
        add("embed", "media", false, false, true, Renderer::Unsupported);
        add("sidebar navbar panel toolbar tabs tab breadcrumb scrollArea split dock skeleton toast statCard dashboard chat message codeBlock artifact thinking promptInput modelSelector", "web-component", true, true, false, Renderer::Unsupported);
        add("image icon", "web-media", false, false, true, Renderer::Unsupported);
        add("head title script style noscript svg math", "document", true, true, false,
            Renderer::Unsupported);
        add("base meta", "document", false, false, true, Renderer::Unsupported);
        const auto children = [&](const char * parent, const char * names) {
            out.at(parent).allowedChildren = words(names);
        };
        children("table", "caption colgroup thead tbody tfoot tr");
        for (const auto * group: {
            "thead",
            "tbody",
            "tfoot"
            })
        children(group, "tr");
        children("tr", "th td");
        children("colgroup", "col");
        for (const auto * group: {
            "ul",
            "ol",
            "menu"
            })
        children(group, "li");
        children("dl", "dt dd");
        children("select", "option optgroup");
        children("optgroup", "option");
        children("option", "text");
        children("datalist", "option");
        children("picture", "source img");
        children("audio", "source track");
        children("video", "source track");
        return out;
    }
    ();
    return result;
}
struct Attribute {
    Kind kind;
    std::unordered_set < std::string > elements;
};
const std::unordered_map < std::string,
Attribute > & attributes() {
    static const auto result = [] {
        std::unordered_map < std::string,
        Attribute > out;
        const auto add = [&](const char * names, Kind kind, const char * elements = "") {
            for (const auto & name: words(names))
            out.emplace(name, Attribute {
                kind,
                words(elements)
                });
        };
        add("id class title role ariaLabel ariaDescription", Kind::Text);
        add("lang dir ariaLive ariaHidden ariaExpanded ariaPressed ariaCurrent ariaControls ariaDescribedby ariaLabelledby ariaAtomic", Kind::Text);
        add("hidden", Kind::Boolean);
        add("spellcheck draggable", Kind::Boolean);
        add("inputmode enterkeyhint autocapitalize", Kind::Text, "input textarea editor");
        add("color", Kind::Text, "icon");
        add("size", Kind::Dimension, "icon");
        add("tabIndex", Kind::Number);
        add("style", Kind::Style);
        add("click change input focus blur submit keydown keyup mouseenter mouseleave",
            Kind::Event);
        add("disabled autofocus", Kind::Boolean,
            "input textarea select button checkbox radio switch option optgroup fieldset");
        add("required readonly", Kind::Boolean, "input textarea editor terminal select");
        add("invalid", Kind::Boolean, "input textarea select");
        add("checked", Kind::Boolean, "input checkbox radio switch");
        add("selected", Kind::Boolean, "option");
        add("multiple", Kind::Boolean, "input select");
        add("open", Kind::Boolean, "details dialog");
        add("href target rel download", Kind::Text, "a link area");
        add("src", Kind::Text, "img image source audio video iframe embed track");
        add("alt loading", Kind::Text, "img image iframe");
        add("width height", Kind::Dimension, "img image icon canvas video iframe embed object");
        add("media", Kind::Text, "source");
        add("type", Kind::Text, "input button source embed object");
        add("name", Kind::Text, "input textarea button select form output iframe checkbox radio switch icon");
        add("value", Kind::Scalar, "input textarea editor terminal button option progress meter output data");
        add("min max step", Kind::Scalar, "input progress meter");
        add("placeholder pattern list accept autocomplete", Kind::Text, "input textarea editor terminal form");
        add("rows cols maxlength minlength", Kind::Number, "textarea editor terminal input");
        add("action method", Kind::Text, "form");
        add("label", Kind::Text, "option optgroup track");
        add("controls autoplay loop muted", Kind::Boolean, "audio video");
        add("preload", Kind::Text, "audio video");
        add("volume", Kind::Number, "audio video");
        add("poster", Kind::Text, "video");
        add("kind srclang", Kind::Text, "track");
        add("allow sandbox", Kind::Text, "iframe");
        add("datetime", Kind::Text, "time del ins");
        add("dir", Kind::Text, "bdi bdo");
        add("for", Kind::Text, "label output");
        add("colspan rowspan", Kind::Number, "td th");
        return out;
    }
    ();
    return result;
}
}

const UIElements::Definition * UIElements::find(const std::string & name) {
    const auto & values = definitions();
    const auto found = values.find(name == "btn"?"button": name);
    return found == values.end()?nullptr: & found->second;
}
const UIElements::Definition & UIElements::require(const std::string & name) {
    const auto * definition = find(name);
    if (definition)
    return * definition;
    std::string message = "UIElementError: elemento desconhecido '" + name + "'.";
    if (!name.empty())
    for (const auto & item: definitions())
    if (item.first != "root" && oneEditApart(name, item.first)) {
        message += " Voce quis dizer '" + item.first + "'?";
        break;
    }
    throw std::runtime_error(message + " Consulte docs/UI.md para nomes e aliases.");
}
std::string UIElements::attributeName(const std::string & name) {
    static const std::unordered_map < std::string,
    std::string > aliases = {
        {
            "classe",
            "class"
        },
        {
            "titulo",
            "title"
        },
        {
            "oculto",
            "hidden"
        },
        {
            "indiceTab",
            "tabIndex"
        },
        {
            "rotuloAcessivel",
            "ariaLabel"
        },
        {
            "descricaoAcessivel",
            "ariaDescription"
        },
        {
            "estilo",
            "style"
        },
        {
            "tipo",
            "type"
        },
        {
            "nome",
            "name"
        },
        {
            "valor",
            "value"
        },
        {
            "desabilitado",
            "disabled"
        },
        {
            "obrigatorio",
            "required"
        },
        {
            "somenteLeitura",
            "readonly"
        },
        {
            "selecionado",
            "selected"
        },
        {
            "marcado",
            "checked"
        },
        {
            "multiplo",
            "multiple"
        },
        {
            "focoAutomatico",
            "autofocus"
        },
        {
            "espacoReservado",
            "placeholder"
        },
        {
            "aberto",
            "open"
        },
        {
            "fonte",
            "src"
        },
        {
            "alternativo",
            "alt"
        },
        {
            "largura",
            "width"
        },
        {
            "altura",
            "height"
        },
        {
            "carregamento",
            "loading"
        },
        {
            "minimo",
            "min"
        },
        {
            "maximo",
            "max"
        },
        {
            "passo",
            "step"
        },
        {
            "lista",
            "list"
        },
        {
            "aceitar",
            "accept"
        },
        {
            "controles",
            "controls"
        },
        {
            "reproducaoAutomatica",
            "autoplay"
        },
        {
            "repetir",
            "loop"
        },
        {
            "mudo",
            "muted"
        },
        {
            "clique",
            "click"
        },
        {
            "alterar",
            "change"
        },
        {
            "entrada",
            "input"
        },
        {
            "foco",
            "focus"
        },
        {
            "desfoco",
            "blur"
        },
        {
            "enviar",
            "submit"
        },
        {
            "teclaPressionada",
            "keydown"
        },
        {
            "teclaSolta",
            "keyup"
        },
        {
            "mouseEntrar",
            "mouseenter"
        },
        {
            "mouseSair",
            "mouseleave"
        }
    };
    const auto found = aliases.find(name);
    return found == aliases.end()?name: found->second;
}
UIElements::AttributeKind UIElements::attribute(const std::string & element,
    const std::string & name) {
    const auto found = attributes().find(name);
    if (found == attributes().end())
    throw std::runtime_error("UIAttributeError: atributo desconhecido '" + name + "'.");
    if (!found->second.elements.empty() &&!found->second.elements.count(element))
    throw std::runtime_error("UIAttributeError: '" + name + "' nao e compativel com " + element + ".");
    return found->second.kind;
}
bool UIElements::booleanAttribute(const std::string & name) {
    const auto found = attributes().find(attributeName(name));
    return found != attributes().end() && found->second.kind == Kind::Boolean;
}
bool UIElements::validAttributeValue(AttributeKind kind, const Value &value) {
    switch(kind) {
    case AttributeKind::Text: return value.tipo == ValueType::STRING;
    case AttributeKind::Boolean: return value.tipo == ValueType::BOOLEAN;
    case AttributeKind::Number: return value.tipo == ValueType::NUMBER && std::isfinite(value.numero);
    case AttributeKind::Scalar: return value.tipo == ValueType::STRING || (value.tipo == ValueType::NUMBER && std::isfinite(value.numero));
    case AttributeKind::Dimension:
        return (value.tipo == ValueType::STYLE_LENGTH && std::isfinite(value.comprimento.value) && value.comprimento.value >= 0 && !styleAngle(value.comprimento.unit)) || (value.tipo == ValueType::NUMBER && std::isfinite(value.numero) && value.numero >= 0);
    case AttributeKind::Style: {
        const auto style = value.tipo == ValueType::NATIVE_OBJECT ? std::dynamic_pointer_cast<StyleObject>(value.nativo) : nullptr;
        return style && style->kind() == StyleObject::Kind::Style;
    }
    case AttributeKind::Event: return value.tipo == ValueType::FUNCTION && value.funcao;
    }
    return false;
}
std::string UIElements::inputType(const std::string & name) {
    static const std::unordered_map < std::string,
    std::string > aliases = {
        {
            "texto",
            "text"
        },
        {
            "senha",
            "password"
        },
        {
            "numero",
            "number"
        },
        {
            "data",
            "date"
        },
        {
            "hora",
            "time"
        },
        {
            "pesquisa",
            "search"
        },
        {
            "telefone",
            "tel"
        },
        {
            "arquivo",
            "file"
        },
        {
            "intervalo",
            "range"
        },
        {
            "cor",
            "color"
        },
        {
            "oculto",
            "hidden"
        }
    };
    const auto alias = aliases.find(name);
    const auto canonical = alias == aliases.end()?name: alias->second;
    static const auto valid = words("text password email number date time datetime search tel url file range color hidden checkbox radio");
    if (!valid.count(canonical))
    throw std::runtime_error("UIAttributeError: tipo de input desconhecido '" + name + "'.");
    return canonical;
}
std::vector < std::string > UIElements::names() {
    std::vector < std::string > result;
    for (const auto & item: definitions())
    if (item.first != "root")
    result.push_back(item.first);
    return result;
}
std::string UIElements::webTagName(const std::string &name) {
    const auto &type = require(name).canonicalName;
    if (type == "root") return "body";
    if (type == "image" || type == "icon") return "img";
    if (type == "sidebar") return "aside";
    if (type == "navbar" || type == "breadcrumb") return "nav";
    if (type == "codeBlock") return "pre";
    if (type == "sidebar" || type == "panel" || type == "toolbar" || type == "tabs" || type == "tab" || type == "scrollArea" || type == "split" || type == "dock" || type == "skeleton" || type == "toast" || type == "statCard" || type == "dashboard" || type == "chat" || type == "message" || type == "artifact" || type == "thinking" || type == "promptInput" || type == "modelSelector") return "div";
    if (type == "text") return "span";
    if (type == "link") return "a";
    if (type == "separator") return "hr";
    if (type == "checkbox" || type == "radio" || type == "switch") return "input";
    if (type == "row" || type == "column" || type == "stack" || type == "card" ||
        type == "tooltip" || type == "badge" || type == "loading") return "div";
    return type;
}
