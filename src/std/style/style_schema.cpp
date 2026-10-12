#include "std/style/style_schema.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <regex>
#include <stdexcept>
#include <unordered_map>

namespace
{
using Kind = StyleSchema::Kind;
using Entry = std::pair<std::string, Kind>;

const std::unordered_map<std::string, Entry> &properties()
{
    static const std::unordered_map<std::string, Entry> values = {
        {"largura", {"largura", Kind::Dimension}}, {"width", {"largura", Kind::Dimension}},
        {"altura", {"altura", Kind::Dimension}}, {"height", {"altura", Kind::Dimension}},
        {"minLargura", {"minLargura", Kind::Dimension}}, {"larguraMinima", {"minLargura", Kind::Dimension}}, {"minWidth", {"minLargura", Kind::Dimension}},
        {"maxLargura", {"maxLargura", Kind::Dimension}}, {"larguraMaxima", {"maxLargura", Kind::Dimension}}, {"maxWidth", {"maxLargura", Kind::Dimension}},
        {"minAltura", {"minAltura", Kind::Dimension}}, {"alturaMinima", {"minAltura", Kind::Dimension}}, {"minHeight", {"minAltura", Kind::Dimension}},
        {"maxAltura", {"maxAltura", Kind::Dimension}}, {"alturaMaxima", {"maxAltura", Kind::Dimension}}, {"maxHeight", {"maxAltura", Kind::Dimension}},
        {"cor", {"cor", Kind::Color}}, {"color", {"cor", Kind::Color}},
        {"fundo", {"fundo", Kind::Color}}, {"background", {"fundo", Kind::Color}},
        {"opacidade", {"opacidade", Kind::Opacity}}, {"opacity", {"opacidade", Kind::Opacity}},
        {"margem", {"margem", Kind::Spacing}}, {"margin", {"margem", Kind::Spacing}},
        {"padding", {"padding", Kind::Spacing}}, {"preenchimento", {"padding", Kind::Spacing}},
        {"margemTopo", {"margemTopo", Kind::Dimension}}, {"marginTop", {"margemTopo", Kind::Dimension}},
        {"margemDireita", {"margemDireita", Kind::Dimension}}, {"marginRight", {"margemDireita", Kind::Dimension}},
        {"margemBaixo", {"margemBaixo", Kind::Dimension}}, {"marginBottom", {"margemBaixo", Kind::Dimension}},
        {"margemEsquerda", {"margemEsquerda", Kind::Dimension}}, {"marginLeft", {"margemEsquerda", Kind::Dimension}},
        {"paddingTopo", {"paddingTopo", Kind::Dimension}}, {"paddingTop", {"paddingTopo", Kind::Dimension}},
        {"paddingDireita", {"paddingDireita", Kind::Dimension}}, {"paddingRight", {"paddingDireita", Kind::Dimension}},
        {"paddingBaixo", {"paddingBaixo", Kind::Dimension}}, {"paddingBottom", {"paddingBaixo", Kind::Dimension}},
        {"paddingEsquerda", {"paddingEsquerda", Kind::Dimension}}, {"paddingLeft", {"paddingEsquerda", Kind::Dimension}},
        {"borda", {"borda", Kind::Generic}}, {"border", {"borda", Kind::Generic}},
        {"bordaCor", {"bordaCor", Kind::Color}}, {"corBorda", {"bordaCor", Kind::Color}}, {"borderColor", {"bordaCor", Kind::Color}},
        {"bordaLargura", {"bordaLargura", Kind::Dimension}}, {"larguraBorda", {"bordaLargura", Kind::Dimension}}, {"borderWidth", {"bordaLargura", Kind::Dimension}},
        {"bordaEstilo", {"bordaEstilo", Kind::Text}}, {"borderStyle", {"bordaEstilo", Kind::Text}},
        {"raio", {"raio", Kind::Dimension}}, {"raioBorda", {"raio", Kind::Dimension}}, {"borderRadius", {"raio", Kind::Dimension}},
        {"fonte", {"fonte", Kind::Text}}, {"fontFamily", {"fonte", Kind::Text}},
        {"estiloFonte", {"estiloFonte", Kind::Text}}, {"fontStyle", {"estiloFonte", Kind::Text}},
        {"tamanhoFonte", {"tamanhoFonte", Kind::Dimension}}, {"fontSize", {"tamanhoFonte", Kind::Dimension}},
        {"pesoFonte", {"pesoFonte", Kind::Generic}}, {"fontWeight", {"pesoFonte", Kind::Generic}},
        {"alinhamento", {"alinhamento", Kind::Text}}, {"textAlign", {"alinhamento", Kind::Text}},
        {"decoracao", {"decoracao", Kind::Text}}, {"textDecoration", {"decoracao", Kind::Text}},
        {"alturaLinha", {"alturaLinha", Kind::Dimension}}, {"lineHeight", {"alturaLinha", Kind::Dimension}},
        {"espacamentoLetras", {"espacamentoLetras", Kind::Dimension}}, {"letterSpacing", {"espacamentoLetras", Kind::Dimension}},
        {"layout", {"layout", Kind::Layout}}, {"display", {"layout", Kind::Layout}},
        {"flex", {"flex", Kind::Generic}},
        {"direcao", {"direcao", Kind::Text}}, {"direction", {"direcao", Kind::Text}}, {"flexDirection", {"direcao", Kind::Text}},
        {"alinhar", {"alinhar", Kind::Text}}, {"alignItems", {"alinhar", Kind::Text}},
        {"justificar", {"justificar", Kind::Text}}, {"justifyContent", {"justificar", Kind::Text}},
        {"gap", {"gap", Kind::Dimension}}, {"colunas", {"colunas", Kind::Generic}}, {"gridColumns", {"colunas", Kind::Generic}},
        {"linhas", {"linhas", Kind::Generic}}, {"gridRows", {"linhas", Kind::Generic}},
        {"posicao", {"posicao", Kind::Position}}, {"position", {"posicao", Kind::Position}},
        {"topo", {"topo", Kind::Dimension}}, {"top", {"topo", Kind::Dimension}},
        {"direita", {"direita", Kind::Dimension}}, {"right", {"direita", Kind::Dimension}},
        {"baixo", {"baixo", Kind::Dimension}}, {"bottom", {"baixo", Kind::Dimension}},
        {"esquerda", {"esquerda", Kind::Dimension}}, {"left", {"esquerda", Kind::Dimension}},
        {"zIndex", {"zIndex", Kind::Generic}},
        {"hover", {"hover", Kind::State}}, {"foco", {"foco", Kind::State}}, {"focus", {"foco", Kind::State}},
        {"ativo", {"ativo", Kind::State}}, {"active", {"ativo", Kind::State}},
        {"desabilitado", {"desabilitado", Kind::State}}, {"disabled", {"desabilitado", Kind::State}},
        {"transicao", {"transicao", Kind::Transition}}, {"transition", {"transicao", Kind::Transition}},
        {"escala", {"escala", Kind::Transform}}, {"scale", {"escala", Kind::Transform}},
        {"rotacao", {"rotacao", Kind::Transform}}, {"rotation", {"rotacao", Kind::Transform}},
        {"moverX", {"moverX", Kind::Transform}}, {"translateX", {"moverX", Kind::Transform}},
        {"moverY", {"moverY", Kind::Transform}}, {"translateY", {"moverY", Kind::Transform}},
        {"sombra", {"sombra", Kind::Shadow}}, {"boxShadow", {"sombra", Kind::Shadow}},
        {"sombraTexto", {"sombraTexto", Kind::Shadow}}, {"textShadow", {"sombraTexto", Kind::Shadow}},
        {"responsivo", {"responsivo", Kind::Responsive}}, {"responsive", {"responsivo", Kind::Responsive}},
        {"tema", {"tema", Kind::Generic}}, {"theme", {"tema", Kind::Generic}}
    };
    return values;
}

std::size_t distance(const std::string &a, const std::string &b)
{
    std::vector<std::size_t> before(b.size() + 1), current(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) before[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        current[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j)
            current[j] = std::min({current[j - 1] + 1, before[j] + 1,
                                   before[j - 1] + (a[i - 1] == b[j - 1] ? 0U : 1U)});
        before.swap(current);
    }
    return before[b.size()];
}

bool dimension(const Value &value)
{
    if (value.tipo == ValueType::NUMBER) return std::isfinite(value.numero);
    if (value.tipo == ValueType::STYLE_LENGTH) return std::isfinite(value.comprimento.value);
    if (value.tipo != ValueType::STRING) return false;
    static const std::regex pattern(R"(^-?(?:[0-9]+(?:\.[0-9]+)?|\.[0-9]+)(?:px|%|vw|vh|rem|em|pt)?$)");
    return value.texto == "auto" || value.texto == "min-content" || value.texto == "max-content" ||
           std::regex_match(value.texto, pattern);
}

bool nonnegative(const Value &value)
{
    return dimension(value) &&
           (value.tipo != ValueType::NUMBER || value.numero >= 0) &&
           (value.tipo != ValueType::STYLE_LENGTH || value.comprimento.value >= 0) &&
           (value.tipo != ValueType::STRING || value.texto.empty() || value.texto.front() != '-');
}

bool requiresNonnegative(const std::string &name)
{
    return name == "largura" || name == "altura" || name == "minLargura" ||
           name == "maxLargura" || name == "minAltura" || name == "maxAltura" ||
           name == "paddingTopo" || name == "paddingDireita" ||
           name == "paddingBaixo" || name == "paddingEsquerda" ||
           name == "bordaLargura" || name == "raio" ||
           name == "tamanhoFonte" || name == "alturaLinha" || name == "gap";
}

void invalid(const std::string &property, const std::string &expected, const Value &value)
{
    throw std::runtime_error("StyleValueError: valor inválido para '" + property + "'. Recebido: " +
                             value.toString() + ". Esperado: " + expected + ".");
}
}

StyleSchema::Property StyleSchema::resolve(const std::string &name)
{
    const auto found = properties().find(name);
    if (found != properties().end()) return {found->second.first, found->second.second};

    std::string suggestion;
    std::size_t best = std::numeric_limits<std::size_t>::max();
    for (const auto &item : properties())
    {
        const std::size_t score = distance(name, item.first);
        if (score < best) { best = score; suggestion = item.first; }
    }
    std::string message = "StylePropertyError: propriedade de estilo desconhecida '" + name + "'.";
    if (best <= 3) message += " Você quis dizer '" + suggestion + "'?";
    throw std::runtime_error(message);
}

void StyleSchema::validate(const Property &property, const Value &value)
{
    switch (property.kind)
    {
    case Kind::Dimension:
        if (!dimension(value)) invalid(property.canonical, "número (px implícito), auto ou dimensão com px, %, vw, vh, rem, em ou pt", value);
        if (requiresNonnegative(property.canonical) && !nonnegative(value))
            invalid(property.canonical, "dimensão não negativa", value);
        break;
    case Kind::Color:
        if (value.tipo != ValueType::STRING || value.texto.empty())
            invalid(property.canonical, "nome de cor, hexadecimal ou função rgb()/hsl() não vazia", value);
        if (value.texto.front() == '#')
        {
            static const std::regex hex(R"(^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$)");
            if (!std::regex_match(value.texto, hex))
                invalid(property.canonical, "hexadecimal #RGB, #RGBA, #RRGGBB ou #RRGGBBAA", value);
        }
        break;
    case Kind::Text:
        if (value.tipo != ValueType::STRING) invalid(property.canonical, "texto", value);
        break;
    case Kind::Layout:
        if (value.tipo != ValueType::STRING ||
            (value.texto != "flex" && value.texto != "grid" && value.texto != "bloco" &&
             value.texto != "block" && value.texto != "inline" && value.texto != "nenhum" && value.texto != "none"))
            invalid(property.canonical, "flex, grid, bloco, block, inline, nenhum ou none", value);
        break;
    case Kind::Position:
        if (value.tipo != ValueType::STRING ||
            (value.texto != "estatica" && value.texto != "static" && value.texto != "relativa" &&
             value.texto != "relative" && value.texto != "absoluta" && value.texto != "absolute" &&
             value.texto != "fixa" && value.texto != "fixed" && value.texto != "sticky"))
            invalid(property.canonical, "posição estática, relativa, absoluta, fixa ou sticky", value);
        break;
    case Kind::Opacity:
        if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) || value.numero < 0 || value.numero > 1)
            invalid(property.canonical, "número entre 0 e 1", value);
        break;
    case Kind::Spacing:
        if (value.tipo == ValueType::LISTA && value.lista)
        {
            if (value.lista->valores.empty() || value.lista->valores.size() > 4)
                invalid(property.canonical, "uma dimensão ou lista de 1 a 4 dimensões", value);
            for (const Value &part : value.lista->valores) if (!dimension(part)) invalid(property.canonical, "lista de dimensões válidas", value);
            if (property.canonical == "padding")
                for (const Value &part : value.lista->valores)
                    if (!nonnegative(part)) invalid(property.canonical, "padding não negativo", value);
        }
        else if (!dimension(value)) invalid(property.canonical, "uma dimensão ou lista de 1 a 4 dimensões", value);
        else if (property.canonical == "padding" && !nonnegative(value))
            invalid(property.canonical, "padding não negativo", value);
        break;
    case Kind::State:
    case Kind::Transition:
    case Kind::Shadow:
    case Kind::Responsive:
        if (value.tipo != ValueType::OBJECT || !value.objeto) invalid(property.canonical, "objeto estruturado", value);
        break;
    case Kind::Transform:
        if (property.canonical == "escala")
        {
            if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) || value.numero < 0)
                invalid(property.canonical, "número finito não negativo", value);
        }
        else if (property.canonical == "rotacao")
        {
            static const std::regex angle(R"(^-?(?:[0-9]+(?:\.[0-9]+)?|\.[0-9]+)(?:deg|rad)$)");
            if (!(value.tipo == ValueType::NUMBER && std::isfinite(value.numero)) &&
                !(value.tipo == ValueType::STRING && std::regex_match(value.texto, angle)))
                invalid(property.canonical, "número de graus ou texto com deg/rad", value);
        }
        else if (!dimension(value))
            invalid(property.canonical, "dimensão válida", value);
        break;
    case Kind::Generic:
        if (property.canonical == "borda" || property.canonical == "bordaLargura")
        {
            if (!nonnegative(value)) invalid(property.canonical, "largura de borda não negativa", value);
        }
        else if (property.canonical == "zIndex")
        {
            if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) ||
                value.numero != std::floor(value.numero))
                invalid(property.canonical, "número inteiro", value);
        }
        else if (property.canonical == "pesoFonte")
        {
            if (value.tipo != ValueType::STRING &&
                !(value.tipo == ValueType::NUMBER && std::isfinite(value.numero) && value.numero > 0))
                invalid(property.canonical, "texto ou número positivo", value);
        }
        else if (property.canonical == "colunas" || property.canonical == "linhas")
        {
            if (value.tipo != ValueType::STRING && value.tipo != ValueType::LISTA &&
                !(value.tipo == ValueType::NUMBER && std::isfinite(value.numero) && value.numero > 0))
                invalid(property.canonical, "número positivo, lista ou texto de trilhas", value);
        }
        break;
    }
}

std::vector<std::string> StyleSchema::spacingSides(const std::string &canonical)
{
    if (canonical == "margem") return {"margemTopo", "margemDireita", "margemBaixo", "margemEsquerda"};
    return {"paddingTopo", "paddingDireita", "paddingBaixo", "paddingEsquerda"};
}
