#include "std/style/style_renderer.hpp"

#include "runtime/core/color_value.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_object.hpp"

#include <sstream>
#include <stdexcept>
#include <vector>
#include <cstdlib>

bool terminalStyleOutputEnabled()
{
    return StyleRenderOptions::terminalOutputEnabled.load(std::memory_order_relaxed) &&
           std::getenv("NO_COLOR") == nullptr && std::getenv("JLS_NO_COLOR") == nullptr;
}

namespace
{
void addBool(const Value &value, const char *name, int code, std::vector<int> &codes)
{
    if (value.tipo != ValueType::BOOLEAN)
        throw std::runtime_error(std::string("StyleValueError: '") + name + "' precisa ser booleano.");
    if (value.booleano) codes.push_back(code);
}

ColorValue colorValue(const Value &value, const std::string &name)
{
    ColorValue color;
    if (value.tipo == ValueType::COLOR) return value.cor;
    if (value.tipo == ValueType::STRING &&
        (ColorValue::parseHex(value.texto, color) || ColorValue::named(value.texto, color))) return color;
    throw std::runtime_error("StyleColorError: cor inválida para '" + name + "'.");
}

std::string ansi(const std::vector<std::string> &order, const StyleMetadata::Properties &properties,
                 const std::string &text)
{
    std::vector<int> codes;
    bool hasForeground = false, hasBackground = false;
    ColorValue foreground, background;
    for (const auto &key : order)
    {
        const auto found = properties.find(key);
        if (found == properties.end()) continue;
        const auto &value = found->second;
        if (key == "cor") { foreground = colorValue(value, key); hasForeground = true; }
        else if (key == "fundo") { background = colorValue(value, key); hasBackground = true; }
        else if (key == "negrito") addBool(value, key.c_str(), 1, codes);
        else if (key == "italico") addBool(value, key.c_str(), 3, codes);
        else if (key == "sublinhado") addBool(value, key.c_str(), 4, codes);
        else
            throw std::runtime_error("StylePropertyContextError: propriedade '" + key + "' não é compatível com terminal.");
    }
    if (!hasForeground && !hasBackground && codes.empty()) return text;
    std::ostringstream prefix;
    prefix << "\x1b[";
    bool separator = false;
    const auto emit = [&](int code)
    {
        if (separator) prefix << ';';
        prefix << code;
        separator = true;
    };
    for (const auto code : codes) emit(code);
    if (hasForeground)
    {
        if (separator) prefix << ';';
        prefix << "38;2;" << static_cast<unsigned>(foreground.red) << ';'
               << static_cast<unsigned>(foreground.green) << ';' << static_cast<unsigned>(foreground.blue);
        separator = true;
    }
    if (hasBackground)
    {
        if (separator) prefix << ';';
        prefix << "48;2;" << static_cast<unsigned>(background.red) << ';'
               << static_cast<unsigned>(background.green) << ';' << static_cast<unsigned>(background.blue);
    }
    return prefix.str() + 'm' + text + "\x1b[0m";
}

StyleMetadata::Ptr combined(const Value &value)
{
    if (!value.style) return nullptr;
    const auto terminal = value.style->forContext("terminal");
    return terminal ? value.style->merged(*terminal) : value.style;
}
}

std::string TerminalStyleRenderer::render(const StyleObject &style) const
{
    const auto rendered = ansi(style.order(), style.properties(), "");
    return terminalStyleOutputEnabled() ? rendered : std::string{};
}

std::string TerminalStyleRenderer::render(const Value &value) const
{
    if (value.style && (value.style->forContext("ui") || value.style->forContext("hover") ||
                        value.style->forContext("focus") || value.style->forContext("active")))
        throw std::runtime_error("StylePropertyContextError: o valor tem propriedades exclusivas de UI e não pode ser renderizado no terminal.");
    const auto style = combined(value);
    if (!style) return value.toString();
    if (!style->allEffects().empty())
        throw std::runtime_error("StyleEffectUnsupportedError: o efeito foi reconhecido e armazenado, mas o renderer de terminal ainda não executa animações.");
    const auto rendered = ansi(style->order(), style->properties(), value.toString());
    return terminalStyleOutputEnabled() ? rendered : value.toString();
}

std::string renderStyledValue(const Value &value)
{
    static const TerminalStyleRenderer renderer;
    return renderer.render(value);
}
