#include "std/ui/ui_renderer.hpp"
#include "std/ui/ui_webview_win32.hpp"
#include <cstdlib>
#include "std/style/style_object.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_registry.hpp"
#include "std/style/style_sheet.hpp"
#include "std/style/style_schema.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/ui/ui_document.hpp"
#include "std/ui/ui_defaults.hpp"
#include "std/ui/ui_layout.hpp"
#include "std/ui/ui_preview_win32.hpp"
#include "runtime/execution/preview_session.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/ui/ui_bitmap.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <iostream>
#include <regex>
#include <exception>
#include <unordered_set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>

namespace
{
    constexpr double rootFontSize = 16.0;

    std::wstring wide(const std::string &utf8)
    {
        if (utf8.empty())
            return {};
        const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(), -1, nullptr, 0);
        if (!size)
            throw std::runtime_error("UIRendererError: texto UTF-8 inválido.");
        std::wstring result(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(), -1, result.data(), size);
        result.pop_back();
        return result;
    }

    using Box = UILayout::Rect;
    using Viewport = UILayout::Viewport;
    using UILayout::pixels;

    COLORREF color(const Value &value, const std::string &name)
    {
        if (value.tipo != ValueType::STRING && value.tipo != ValueType::COLOR)
            throw std::runtime_error("UIStyleError: '" + name + "' exige cor textual.");
        const std::string s = value.tipo == ValueType::COLOR ? value.cor.toHex() : value.texto;
        static const std::unordered_map<std::string, COLORREF> names = {
            {"white", RGB(255, 255, 255)}, {"branco", RGB(255, 255, 255)}, {"black", RGB(0, 0, 0)}, {"preto", RGB(0, 0, 0)}, {"red", RGB(255, 0, 0)}, {"vermelho", RGB(255, 0, 0)}, {"green", RGB(0, 128, 0)}, {"verde", RGB(0, 128, 0)}, {"blue", RGB(0, 0, 255)}, {"azul", RGB(0, 0, 255)}, {"gray", RGB(128, 128, 128)}, {"cinza", RGB(128, 128, 128)}};
        const auto named = names.find(s);
        if (named != names.end())
            return named->second;
        try
        {
            static const std::regex rgbPattern(
                R"(^rgba?\(\s*([0-9]{1,3})\s*,\s*([0-9]{1,3})\s*,\s*([0-9]{1,3})(?:\s*,\s*(?:0(?:\.[0-9]+)?|1(?:\.0+)?))?\s*\)$)");
            std::smatch rgbMatch;
            if (std::regex_match(s, rgbMatch, rgbPattern))
            {
                const int red = std::stoi(rgbMatch[1].str());
                const int green = std::stoi(rgbMatch[2].str());
                const int blue = std::stoi(rgbMatch[3].str());
                if (red > 255 || green > 255 || blue > 255)
                    throw std::out_of_range("rgb");
                return RGB(red, green, blue);
            }
            if ((s.size() == 4 || s.size() == 5) && s[0] == '#')
            {
                const auto nibble = [](char ch)
                { return static_cast<unsigned>(std::stoul(std::string(1, ch), nullptr, 16)); };
                return RGB(nibble(s[1]) * 17, nibble(s[2]) * 17, nibble(s[3]) * 17);
            }
            if ((s.size() == 7 || s.size() == 9) && s[0] == '#')
            {
                const auto byte = [&](size_t at)
                { return static_cast<unsigned>(std::stoul(s.substr(at, 2), nullptr, 16)); };
                return RGB(byte(1), byte(3), byte(5));
            }
        }
        catch (...)
        {
        }
        throw std::runtime_error("UIStyleError: cor inválida em '" + name + "'.");
    }

    const Value *property(const std::shared_ptr<StyleObject> &style, const std::string &name)
    {
        if (!style)
            return nullptr;
        const auto found = style->properties().find(name);
        return found == style->properties().end() ? nullptr : &found->second;
    }

    void validateNativeStyle(const std::shared_ptr<StyleObject> &style)
    {
        if (!style)
            return;
        if (style->metadata() && !style->metadata()->allEffects().empty())
            throw std::runtime_error("UIStyleEffectUnsupportedError: o efeito foi reconhecido e armazenado, mas o renderer Win32 ainda não executa animações.");
        for (const auto &name : style->order())
        {
            const auto schema = StyleSchema::resolve(name);
            if (!schema.nativeSupported)
                throw std::runtime_error("UIRendererError: propriedade '" + name + "' nao suportada neste renderer Win32.");
            const auto &value = style->properties().at(name);
            if (schema.kind == StyleSchema::Kind::State)
                validateNativeStyle(std::dynamic_pointer_cast<StyleObject>(value.nativo));
            if (name == "posicao" && value.texto == "sticky")
                throw std::runtime_error("UIRendererError: valor '" + value.texto + "' de '" + name + "' nao suportado neste renderer Win32.");
        }
    }

    std::string attributeText(const UIElement &element, const std::string &name)
    {
        const auto found = element.attributes.find(name);
        return found != element.attributes.end() && found->second.tipo == ValueType::STRING ? found->second.texto : "";
    }

    bool attributeFlag(const UIElement &element, const std::string &name)
    {
        const auto found = element.attributes.find(name);
        return found != element.attributes.end() && found->second.tipo == ValueType::BOOLEAN && found->second.booleano;
    }

    bool choiceElement(const UIElement &element)
    {
        return element.elementType == "checkbox" || element.elementType == "radio" || element.elementType == "switch";
    }

    double attributeNumber(const UIElement &element, const std::string &name, double fallback)
    {
        const auto found = element.attributes.find(name);
        if (found == element.attributes.end())
            return fallback;
        if (found->second.tipo == ValueType::NUMBER)
            return found->second.numero;
        if (found->second.tipo == ValueType::STRING)
            try
            {
                return std::stod(found->second.texto);
            }
            catch (...)
            {
                return fallback;
            }
        return fallback;
    }

    std::shared_ptr<StyleObject> resolveElementStyle(const UIElement &element, const std::shared_ptr<StyleSheet> &sheet,
                                                     const std::unordered_set<std::string> &states,
                                                     const std::shared_ptr<StyleObject> &defaults = nullptr)
    {
        auto rules = sheet
                         ? sheet->resolve(element.elementType, attributeText(element, "class"), attributeText(element, "id"))
                         : StyleRegistry::resolve(element.elementType, attributeText(element, "class"), attributeText(element, "id"));
        auto resolved = StyleRegistry::compose(defaults, rules);
        if (element.textStyle)
            resolved = StyleRegistry::compose(resolved, element.textStyle->toUIStyle());
        const auto inlineStyle = element.attributes.find("style");
        if (inlineStyle != element.attributes.end())
            resolved = StyleRegistry::compose(resolved, std::dynamic_pointer_cast<StyleObject>(inlineStyle->second.nativo));

        const bool requiredEmpty = attributeFlag(element, "required") &&
                                   attributeText(element, "value").empty() && element.text.empty();
        const bool invalid = attributeFlag(element, "invalid") || requiredEmpty;
        struct StateBinding
        {
            const char *name;
            const char *alias;
            bool active;
        };
        const StateBinding bindings[] = {
            {"hover", nullptr, states.count("hover") != 0},
            {"foco", "focus", states.count("foco") != 0 || states.count("focus") != 0},
            {"ativo", "active", states.count("ativo") != 0 || states.count("active") != 0},
            {"desabilitado", "disabled", attributeFlag(element, "disabled") || states.count("desabilitado") != 0 || states.count("disabled") != 0},
            {"marcado", "checked", attributeFlag(element, "checked") || states.count("marcado") != 0 || states.count("checked") != 0},
            {"selecionado", "selected", attributeFlag(element, "selected") || states.count("selecionado") != 0 || states.count("selected") != 0},
            {"readOnly", "readonly", attributeFlag(element, "readonly") || states.count("readOnly") != 0 || states.count("readonly") != 0},
            {"invalid", "ariaInvalid", invalid || states.count("invalid") != 0},
        };
        for (const auto &binding : bindings)
        {
            if (!binding.active)
                continue;
            const Value *value = property(resolved, binding.name);
            if (!value && binding.alias)
                value = property(resolved, binding.alias);
            if (value && value->tipo == ValueType::NATIVE_OBJECT)
                resolved = StyleRegistry::compose(resolved, std::dynamic_pointer_cast<StyleObject>(value->nativo));
        }
        return resolved;
    }

    bool displayNone(const std::shared_ptr<StyleObject> &style)
    {
        const Value *display = property(style, "layout");
        return display && display->tipo == ValueType::STRING &&
               (display->texto == "none" || display->texto == "nenhum");
    }

    struct Control
    {
        HWND handle = nullptr;
        std::shared_ptr<UIElement> element;
        HBRUSH brush = nullptr;
        HFONT font = nullptr;
        std::wstring fontKey;
        COLORREF foreground = RGB(0, 0, 0);
        COLORREF backgroundColor = RGB(255, 255, 255);
        COLORREF borderColor = RGB(100, 100, 100);
        COLORREF accentColor = RGB(79, 70, 229);
        int borderWidth = 0;
        int radius = 0;
        int zIndex = 0;
        bool background = false;
        std::shared_ptr<UIBitmap> image;
        std::vector<std::shared_ptr<UIElement>> options;
        std::vector<std::shared_ptr<StyleObject>> optionStyles;
        std::vector<unsigned char> bitmapPixels;
        COLORREF bitmapBackground = 0;
    };

    struct PreviewPresentation
    {
        UIViewport viewport;
        UIPreviewSettings settings;
        int width, height, x, y;
    };

    struct WindowState
    {
        HBRUSH brush = nullptr, hostBrush = nullptr;
        HWND host = nullptr, documentWindow = nullptr;
        UIDocument document;
        UIViewport viewport;
        UIPreviewSettings preview;
        std::shared_ptr<StyleObject> legacyStyle;
        std::unique_ptr<UIPreviewChrome> chrome;
        bool ready = false, rebuilding = false, refreshRequested = false;
        std::unordered_map<const UIElement *, std::shared_ptr<StyleObject>> styleCache;
        UILayout::Node layoutTree;
        HFONT font = nullptr;
        COLORREF background = RGB(255, 255, 255);
        COLORREF foreground = RGB(0, 0, 0);
        int gap = 10;
        int radius = 0;
        int rootFont = 16;
        int logicalWidth = 800;
        int logicalHeight = 600;
        double previewScale = 1.0;
        std::shared_ptr<UIElement> root;
        std::vector<Control> controls;
        std::unordered_map<const UIElement *, size_t> controlIndex;
        std::shared_ptr<StyleSheet> sheet;
        std::unordered_map<const UIElement *, const UIElement *> parents;
        std::unordered_map<const UIElement *, std::unordered_set<std::string>> states;
        std::exception_ptr failure;
    };

    std::shared_ptr<StyleObject> elementStyle(const UIElement &element, WindowState &state)
    {
        const auto cached = state.styleCache.find(&element);
        if (cached != state.styleCache.end())
            return cached->second;
        auto defaults = UIDefaultStyles::element(element.elementType, state.preview, state.legacyStyle);
        const auto parent = state.parents.find(&element);
        if (parent != state.parents.end())
        {
            const auto inherited = elementStyle(*parent->second, state);
            std::vector<std::string> order;
            std::unordered_map<std::string, Value> values;
            for (const char *name : {"cor", "fundo", "fonte", "tamanhoFonte", "pesoFonte", "estiloFonte", "alinhamento"})
                if (const auto *value = property(inherited, name))
                {
                    order.push_back(name);
                    values.emplace(name, *value);
                }
            defaults = StyleRegistry::compose(std::make_shared<StyleObject>(StyleObject::Kind::Style, order, values), defaults);
        }
        auto result = resolveElementStyle(element, state.sheet, state.states[&element], defaults);
        state.styleCache.emplace(&element, result);
        return result;
    }

    void layout(HWND window, WindowState &state);
    LRESULT CALLBACK elementProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

    bool containerType(const std::string &type)
    {
        return UIElements::require(type).renderer == UIElements::Renderer::Container;
    }

    int fontWeight(const std::shared_ptr<StyleObject> &style, bool)
    {
        const Value *weight = property(style, "pesoFonte");
        if (!weight)
            return FW_NORMAL;
        if (weight->tipo == ValueType::NUMBER)
            return std::clamp(static_cast<int>(std::lround(weight->numero)), 100, 900);
        if (weight->tipo == ValueType::STRING)
        {
            if (weight->texto == "bold" || weight->texto == "negrito")
                return FW_BOLD;
            if (weight->texto == "light" || weight->texto == "leve")
                return FW_LIGHT;
        }
        return FW_NORMAL;
    }

    std::wstring fontFamily(const std::shared_ptr<StyleObject> &style)
    {
        const Value *family = property(style, "fonte");
        return family && family->tipo == ValueType::STRING ? wide(family->texto) : L"Segoe UI";
    }

    HFONT createFont(int size, int weight, const std::wstring &family, bool italic = false, bool underline = false, bool strikeout = false)
    {
        return CreateFontW(-std::max(8, size), 0, 0, 0, weight, italic ? TRUE : FALSE,
                           underline ? TRUE : FALSE, strikeout ? TRUE : FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, family.c_str());
    }

    void applyControlStyle(Control &control, const std::shared_ptr<StyleObject> &style, WindowState &state)
    {
        const auto &element = *control.element;
        const auto &semantic = element.elementType;
        const Viewport viewport{state.logicalWidth, state.logicalHeight};
        int fontSize = state.rootFont;
        if (const auto *value = property(style, "tamanhoFonte"))
            fontSize = pixels(*value, state.rootFont, viewport, state.rootFont, "tamanhoFonte");
        const bool heading = semantic.size() == 2 && semantic[0] == 'h' && semantic[1] >= '1' && semantic[1] <= '6';

        const auto *fontStyle = property(style, "estiloFonte");
        const auto *decoration = property(style, "decoracao");
        const auto *boldFlag = property(style, "negrito");
        const auto *italicFlag = property(style, "italico");
        const auto *underlineFlag = property(style, "sublinhado");
        const bool italic = semantic == "em" || semantic == "i" ||
                            (italicFlag && italicFlag->tipo == ValueType::BOOLEAN && italicFlag->booleano) ||
                            (fontStyle && (fontStyle->texto == "italic" || fontStyle->texto == "italico"));
        const bool underline = semantic == "u" || semantic == "ins" || semantic == "link" || semantic == "a" ||
                               (underlineFlag && underlineFlag->tipo == ValueType::BOOLEAN && underlineFlag->booleano) ||
                               (decoration && (decoration->texto == "underline" || decoration->texto == "sublinhado"));
        const bool strikeout = semantic == "del" || semantic == "s" ||
                               (decoration && (decoration->texto == "line-through" || decoration->texto == "riscado"));
        const bool code = semantic == "pre" || semantic == "code" || semantic == "kbd" || semantic == "samp";
        const auto family = code ? std::wstring(L"Consolas") : fontFamily(style);
        const int weight = semantic == "strong" || semantic == "b" ||
                                   (boldFlag && boldFlag->tipo == ValueType::BOOLEAN && boldFlag->booleano)
                               ? FW_BOLD
                               : fontWeight(style, heading);
        const int physicalFont = static_cast<int>(std::lround(fontSize * state.previewScale));
        const auto key = family + L"|" + std::to_wstring(physicalFont) + L"|" + std::to_wstring(weight) +
                         L"|" + std::to_wstring(italic) + std::to_wstring(underline) + std::to_wstring(strikeout);
        if (control.fontKey != key)
        {
            HFONT next = createFont(physicalFont, weight, family, italic, underline, strikeout);
            if (!next)
                throw std::runtime_error("UIRendererError: falha ao criar a fonte do controle.");
            SendMessageW(control.handle, WM_SETFONT, reinterpret_cast<WPARAM>(next), FALSE);
            if (control.font)
                DeleteObject(control.font);
            control.font = next;
            control.fontKey = key;
        }
        control.foreground = property(style, "cor") ? color(*property(style, "cor"), "cor") : state.foreground;
        control.backgroundColor = property(style, "fundo") ? color(*property(style, "fundo"), "fundo") : state.background;
        if (const auto *opacity = property(style, "opacidade"))
        {
            COLORREF behind = state.background;
            const auto parent = state.parents.find(&element);
            if (parent != state.parents.end())
            {
                const auto parentStyle = elementStyle(*parent->second, state);
                if (const auto *background = property(parentStyle, "fundo"))
                    behind = color(*background, "fundo");
            }
            const auto blend = [&](COLORREF source)
            {
                const auto mix = [&](int a, int b)
                { return static_cast<BYTE>(std::lround(a * opacity->numero + b * (1 - opacity->numero))); };
                return RGB(mix(GetRValue(source), GetRValue(behind)), mix(GetGValue(source), GetGValue(behind)), mix(GetBValue(source), GetBValue(behind)));
            };
            control.foreground = blend(control.foreground);
            control.backgroundColor = blend(control.backgroundColor);
        }
        if (control.brush)
            DeleteObject(control.brush);
        control.brush = CreateSolidBrush(control.backgroundColor);
        control.borderColor = property(style, "bordaCor") ? color(*property(style, "bordaCor"), "bordaCor") : RGB(203, 210, 220);
        control.accentColor = property(style, "cor") ? color(*property(style, "cor"), "cor") : RGB(79, 70, 229);
        control.borderWidth = property(style, "bordaLargura") ? static_cast<int>(std::lround(pixels(*property(style, "bordaLargura"), state.logicalWidth, viewport, fontSize, "bordaLargura") * state.previewScale)) : 0;
        control.radius = property(style, "raio") ? static_cast<int>(std::lround(pixels(*property(style, "raio"), state.logicalWidth, viewport, fontSize, "raio") * state.previewScale)) : 0;
        control.zIndex = property(style, "zIndex") ? static_cast<int>(property(style, "zIndex")->numero) : 0;
        if (element.elementType == "input")
        {
            const WORD margin = static_cast<WORD>(std::max(4, static_cast<int>(std::lround(10 * state.previewScale))));
            SendMessageW(control.handle, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(margin, margin));
        }
    }

    void addControl(HWND parent, const std::shared_ptr<UIElement> &element, WindowState &state)
    {
        if (element->elementType == "root")
        {
            for (const auto &child : element->children)
                addControl(parent, child, state);
            return;
        }
        const auto style = elementStyle(*element, state);
        const auto renderer = UIElements::require(element->elementType).renderer;
        validateNativeStyle(style);
        if (renderer == UIElements::Renderer::Metadata)
            return;
        if (renderer == UIElements::Renderer::Unsupported)
            throw std::runtime_error("UIRendererError: elemento '" + element->elementType + "' nao suportado neste renderer Win32.");
        if (renderer != UIElements::Renderer::Container && renderer != UIElements::Renderer::Select &&
            !element->children.empty())
            throw std::runtime_error("UIRendererError: conteudo visual filho de '" + element->elementType + "' nao suportado neste renderer Win32; use um container.");
        if (renderer != UIElements::Renderer::Container)
            if (const auto *lay = property(style, "layout"))
                if (lay->texto == "grid")
                    throw std::runtime_error("UIRendererError: layout '" + lay->texto + "' em '" + element->elementType + "' nao suportado neste renderer Win32; use um container.");
        if (element->elementType == "picture")
            for (const auto &child : element->children)
                if (child->elementType == "source" && !attributeText(*child, "media").empty())
                    throw std::runtime_error("UIRendererError: picture responsivo por media nao suportado neste renderer Win32; use img.");
        if (attributeFlag(*element, "hidden") || displayNone(style))
            return;
        if (element->elementType == "input" && attributeText(*element, "type") == "hidden")
            return;
        if (element->elementType == "dialog" && !attributeFlag(*element, "open"))
            return;
        const bool container = containerType(element->elementType);
        const bool styledContainer = container && (property(style, "fundo") || property(style, "bordaLargura"));
        HWND handle = nullptr;
        DWORD flags = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
        if (const auto *visibility = property(style, "visibilidade"))
            if (visibility->texto == "hidden" || visibility->texto == "oculto")
                flags &= ~WS_VISIBLE;
        const int tabIndex = static_cast<int>(std::lround(attributeNumber(*element, "tabIndex", -1)));
        if (tabIndex >= 0)
            flags |= WS_TABSTOP;
        if (property(style, "bordaLargura") && element->elementType != "button" && !styledContainer)
            flags |= WS_BORDER;
        const auto value = element->attributes.find("value");
        const std::wstring text = wide(element->text.empty() && value != element->attributes.end() ? value->second.toString() : element->text);
        if (styledContainer)
            handle = CreateWindowExW(0, L"STATIC", L"", flags | SS_NOTIFY | SS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        else if (!container)
        {
            const std::string &type = element->elementType;
            if (type == "img")
                handle = CreateWindowExW(0, L"STATIC", text.c_str(), flags | SS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "button")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "checkbox" || type == "switch")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "radio")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "input" || type == "textarea")
            {
                DWORD edit = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
                if (type == "textarea")
                    edit = WS_TABSTOP | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL;
                const auto inputType = attributeText(*element, "type");
                if (!inputType.empty() && inputType != "text" && inputType != "password" && inputType != "email" && inputType != "search" && inputType != "tel" && inputType != "url" && inputType != "number" && inputType != "hidden")
                    throw std::runtime_error("UIRendererError: input type='" + inputType + "' nao suportado neste renderer Win32.");
                if (inputType == "number")
                    edit |= ES_NUMBER;
                if (inputType == "password")
                    edit |= ES_PASSWORD;
                handle = CreateWindowExW(0, L"EDIT", text.c_str(), flags | edit, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
            else if (type == "select")
            {
                if (attributeFlag(*element, "multiple"))
                    handle = CreateWindowExW(0, L"LISTBOX", L"", flags | WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_MULTIPLESEL | LBS_NOTIFY, 0, 0, 1, 120, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
                else
                    handle = CreateWindowExW(0, L"COMBOBOX", L"", flags | WS_BORDER | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                             0, 0, 1, 120, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
            else if (type == "progress" || type == "meter")
                handle = CreateWindowExW(0, PROGRESS_CLASSW, L"", flags | PBS_SMOOTH, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "hr" || type == "separator")
                handle = CreateWindowExW(0, L"STATIC", L"", flags | SS_ETCHEDHORZ, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else
            {
                DWORD align = SS_LEFT | SS_CENTERIMAGE;
                if (const Value *value = property(style, "alinhamento"))
                    if (value->tipo == ValueType::STRING)
                    {
                        if (value->texto == "center" || value->texto == "centro")
                            align = SS_CENTER | SS_CENTERIMAGE;
                        else if (value->texto == "right" || value->texto == "direita")
                            align = SS_RIGHT | SS_CENTERIMAGE;
                    }
                handle = CreateWindowExW(0, L"STATIC", text.c_str(), flags | align | SS_NOTIFY, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
        }
        if (handle)
        {
            Control control;
            control.handle = handle;
            control.element = element;
            control.background = styledContainer;
            if (element->elementType == "img")
            {
                const auto source = attributeText(*element, "src");
                if (source.empty())
                    throw std::runtime_error("UIAttributeError: img exige src/fonte.");
                try
                {
                    control.image = std::make_shared<UIBitmap>(source);
                }
                catch (const std::exception &error)
                {
                    throw std::runtime_error("UIRendererError: img: " + std::string(error.what()));
                }
            }
            applyControlStyle(control, style, state);
            if (attributeFlag(*element, "disabled"))
                EnableWindow(handle, FALSE);
            if (attributeFlag(*element, "hidden"))
                ShowWindow(handle, SW_HIDE);
            if (element->elementType == "progress" || element->elementType == "meter")
            {
                const int minimum = static_cast<int>(std::lround(attributeNumber(*element, "min", 0)));
                const int maximum = static_cast<int>(std::lround(attributeNumber(*element, "max", 100)));
                const int value = static_cast<int>(std::lround(attributeNumber(*element, "value", minimum)));
                SendMessageW(handle, PBM_SETRANGE32, minimum, std::max(minimum + 1, maximum));
                SendMessageW(handle, PBM_SETPOS, std::clamp(value, minimum, std::max(minimum + 1, maximum)), 0);
                SendMessageW(handle, PBM_SETBARCOLOR, 0, control.accentColor);
                SendMessageW(handle, PBM_SETBKCOLOR, 0, control.backgroundColor);
            }
            const std::string accessibleLabel = attributeText(*element, "ariaLabel");
            if (!accessibleLabel.empty() && element->text.empty())
                SetWindowTextW(handle, wide(accessibleLabel).c_str());
            if (element->elementType == "img")
                SetWindowTextW(handle, wide(attributeText(*element, "alt")).c_str());
            if (element->elementType == "select")
            {
                const bool multiple = attributeFlag(*element, "multiple");
                int optionIndex = 0;
                const auto addOption = [&](const std::shared_ptr<UIElement> &option)
                {
                    if (option->elementType != "option")
                        return;
                    if (attributeFlag(*option, "disabled"))
                        throw std::runtime_error("UIRendererError: option disabled nao suportado neste renderer Win32.");
                    const auto optionDefaults = UIDefaultStyles::element("option", state.preview, state.legacyStyle);
                    const auto optionStyle = resolveElementStyle(*option, state.sheet, {}, optionDefaults);
                    validateNativeStyle(optionStyle);
                    const auto value = option->attributes.find("value");
                    const auto label = attributeText(*option, "label");
                    const std::wstring optionText = wide(!label.empty() ? label : !option->text.empty()           ? option->text
                                                                              : value != option->attributes.end() ? value->second.toString()
                                                                                                                  : "");
                    SendMessageW(handle, multiple ? LB_ADDSTRING : CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(optionText.c_str()));
                    control.options.push_back(option);
                    control.optionStyles.push_back(optionStyle);
                    if (attributeFlag(*option, "selected"))
                        SendMessageW(handle, multiple ? LB_SETSEL : CB_SETCURSEL, multiple ? TRUE : optionIndex, multiple ? optionIndex : 0);
                    ++optionIndex;
                };
                for (const auto &option : element->children)
                {
                    if (option->elementType == "option")
                        addOption(option);
                    else if (option->elementType == "optgroup")
                    {
                        if (attributeFlag(*option, "disabled"))
                            throw std::runtime_error("UIRendererError: optgroup disabled nao suportado neste renderer Win32.");
                        for (const auto &groupedOption : option->children)
                            addOption(groupedOption);
                    }
                }
                if (!multiple && !element->children.empty() && SendMessageW(handle, CB_GETCURSEL, 0, 0) == CB_ERR)
                    SendMessageW(handle, CB_SETCURSEL, 0, 0);
            }
            if (attributeFlag(*element, "readonly") && (element->elementType == "input" || element->elementType == "textarea"))
                SendMessageW(handle, EM_SETREADONLY, TRUE, 0);
            const std::string placeholder = attributeText(*element, "placeholder");
            if (!placeholder.empty() && (element->elementType == "input" || element->elementType == "textarea"))
            {
                const std::wstring hint = wide(placeholder);
                SendMessageW(handle, 0x1501, TRUE, reinterpret_cast<LPARAM>(hint.c_str()));
            }
            state.controlIndex[element.get()] = state.controls.size();
            state.controls.push_back(control);
            if (!SetWindowSubclass(handle, elementProc, 1, reinterpret_cast<DWORD_PTR>(&state)))
                throw std::runtime_error("UIRendererError: falha ao registrar eventos do elemento.");
        }
        if (element->elementType != "select")
            for (const auto &child : element->children)
                if (element->elementType != "details" || attributeFlag(*element, "open") || child->elementType == "summary")
                    addControl(parent, child, state);
    }

    void roundControl(HWND handle, const Box &box, int radius)
    {
        if (!handle)
            return;
        if (radius <= 0)
        {
            SetWindowRgn(handle, nullptr, TRUE);
            return;
        }
        HRGN region = CreateRoundRectRgn(0, 0, box.width + 1, box.height + 1, radius * 2, radius * 2);
        if (region && !SetWindowRgn(handle, region, TRUE))
            DeleteObject(region);
    }

    std::pair<int, int> intrinsicSize(const UIElement &element, const std::shared_ptr<StyleObject> &, int font, WindowState &state)
    {
        const auto found = state.controlIndex.find(&element);
        int width = 0;
        int height = UIDefaultStyles::contentHeight(element.elementType, font);
        const Viewport viewport{state.logicalWidth, state.logicalHeight};
        if (element.elementType == "img" && found != state.controlIndex.end() && state.controls[found->second].image)
        {
            width = state.controls[found->second].image->width();
            height = state.controls[found->second].image->height();
            for (const char *name : {"width", "height"})
            {
                const auto value = element.attributes.find(name);
                if (value == element.attributes.end())
                    continue;
                const int measured = pixels(value->second, std::string(name) == "width" ? viewport.width : viewport.height, viewport, font, name);
                if (std::string(name) == "width")
                    width = measured;
                else
                    height = measured;
            }
            return {width, height};
        }

        HDC dc = GetDC(found != state.controlIndex.end() ? state.controls[found->second].handle : state.documentWindow);
        HGDIOBJ previous = nullptr;
        if (dc && found != state.controlIndex.end() && state.controls[found->second].font)
            previous = SelectObject(dc, state.controls[found->second].font);
        const auto measure = [&](const std::string &value)
        {
            SIZE measured{};
            if (dc && !value.empty())
            {
                const auto label = wide(value);
                GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &measured);
            }
            return std::pair<int, int>{static_cast<int>(std::ceil(measured.cx / state.previewScale)),
                                       static_cast<int>(std::ceil(measured.cy / state.previewScale))};
        };
        const auto value = element.attributes.find("value");
        const auto label = !element.text.empty() ? element.text : value != element.attributes.end() ? value->second.toString()
                                                                                                    : std::string{};
        const auto textSize = measure(label);
        const auto type = element.elementType;
        if (type == "button")
        {
            width = textSize.first;
            height = std::max(height, textSize.second);
        }
        else if (type == "input")
        {
            const auto placeholder = measure(attributeText(element, "placeholder"));
            width = std::clamp(std::max({180, textSize.first, placeholder.first}) + 28, 180, 380);
        }
        else if (type == "textarea")
            width = 300;
        else if (type == "select")
        {
            int widest = 0;
            for (const auto &option : element.children)
            {
                const auto inspect = [&](const UIElement &candidate)
                {
                    if (candidate.elementType != "option")
                        return;
                    const auto optionValue = candidate.attributes.find("value");
                    const auto optionLabel = attributeText(candidate, "label");
                    const std::string optionText = !optionLabel.empty() ? optionLabel : !candidate.text.empty()                 ? candidate.text
                                                                                    : optionValue != candidate.attributes.end() ? optionValue->second.toString()
                                                                                                                                : std::string{};
                    widest = std::max(widest, measure(optionText).first);
                };
                inspect(*option);
                if (option->elementType == "optgroup")
                    for (const auto &nested : option->children)
                        inspect(*nested);
            }
            width = attributeFlag(element, "multiple") ? 180 : std::clamp(widest + 46, 120, 360);
        }
        else if (type == "checkbox" || type == "radio" || type == "switch")
            width = textSize.first + (type == "switch" ? 38 : 24);
        else if (type == "progress" || type == "meter")
            width = 180;
        else
            width = textSize.first;
        if (previous)
            SelectObject(dc, previous);
        if (dc)
            ReleaseDC(found != state.controlIndex.end() ? state.controls[found->second].handle : state.documentWindow, dc);
        return {width, height};
    }
    void arrange(const UILayout::Node &node, WindowState &state)
    {
        if (!node.visible)
            return;
        const auto found = state.controlIndex.find(node.element.get());
        if (found != state.controlIndex.end())
        {
            auto &item = state.controls[found->second];
            const auto &box = node.box.border;
            const Box physical{static_cast<int>(std::lround(box.x * state.previewScale)), static_cast<int>(std::lround(box.y * state.previewScale)),
                               std::max(1, static_cast<int>(std::lround(box.width * state.previewScale))), std::max(1, static_cast<int>(std::lround(box.height * state.previewScale)))};
            const bool combo = node.element->elementType == "select" && !attributeFlag(*node.element, "multiple");
            MoveWindow(item.handle, physical.x, physical.y, physical.width, physical.height + (combo ? static_cast<int>(200 * state.previewScale) : 0), TRUE);
            if (!combo)
                roundControl(item.handle, physical, item.radius);
        }
        for (const auto &child : node.children)
            arrange(child, state);
    }

    void applyZOrder(WindowState &state)
    {
        std::vector<Control *> ordered;
        ordered.reserve(state.controls.size());
        for (Control &control : state.controls)
            ordered.push_back(&control);
        std::stable_sort(ordered.begin(), ordered.end(), [](const Control *left, const Control *right)
                         {
        const int leftLayer = left->zIndex * 2 + (left->background ? 0 : 1);
        const int rightLayer = right->zIndex * 2 + (right->background ? 0 : 1);
        return leftLayer < rightLayer; });
        for (Control *control : ordered)
            SetWindowPos(control->handle, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void layout(HWND, WindowState &state)
    {
        state.styleCache.clear();
        const Viewport viewport{state.logicalWidth, state.logicalHeight};
        state.layoutTree = UILayout::measure(state.root, viewport, [&](const UIElement &element)
                                             { return elementStyle(element, state); }, [&](const UIElement &element, const std::shared_ptr<StyleObject> &style, int font)
                                             { return intrinsicSize(element, style, font, state); }, state.rootFont, state.gap);
        arrange(state.layoutTree, state);
        applyZOrder(state);
        if (state.chrome)
            state.chrome->place();
    }

    void emitEvent(WindowState &state, const std::shared_ptr<UIElement> &element, HWND handle,
                   const std::string &name, WPARAM key = 0)
    {
        const auto found = element->events.find(name);
        if (found == element->events.end())
            return;
        auto *event = new Object();
        event->definir("type", Value::fromString(name));
        event->definir("id", Value::fromString(attributeText(*element, "id")));
        const int length = GetWindowTextLengthW(handle);
        std::wstring content(static_cast<size_t>(length) + 1, L'\0');
        GetWindowTextW(handle, content.data(), length + 1);
        const int size = WideCharToMultiByte(CP_UTF8, 0, content.data(), length, nullptr, 0, nullptr, nullptr);
        std::string text(size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, content.data(), length, text.data(), size, nullptr, nullptr);
        Value eventValue = Value::fromString(text);
        if (element->elementType == "select")
        {
            const auto item = std::find_if(state.controls.begin(), state.controls.end(), [&](const auto &control)
                                           { return control.handle == handle; });
            const auto optionValue = [&](int index)
            {
                const auto &option = *item->options[static_cast<size_t>(index)];
                const auto value = option.attributes.find("value");
                return value == option.attributes.end() ? Value::fromString(option.text) : value->second;
            };
            if (item != state.controls.end() && attributeFlag(*element, "multiple"))
            {
                auto *values = new List();
                const auto count = SendMessageW(handle, LB_GETSELCOUNT, 0, 0);
                if (count > 0)
                {
                    std::vector<int> indexes(static_cast<size_t>(count));
                    const auto size = SendMessageW(handle, LB_GETSELITEMS, static_cast<WPARAM>(count), reinterpret_cast<LPARAM>(indexes.data()));
                    for (LRESULT i = 0; i < size; ++i)
                        if (indexes[static_cast<size_t>(i)] >= 0 && static_cast<size_t>(indexes[static_cast<size_t>(i)]) < item->options.size())
                            values->adicionar(optionValue(indexes[static_cast<size_t>(i)]));
                }
                eventValue = Value::fromLista(values);
            }
            else if (item != state.controls.end())
            {
                const auto selected = SendMessageW(handle, CB_GETCURSEL, 0, 0);
                if (selected >= 0 && static_cast<size_t>(selected) < item->options.size())
                    eventValue = optionValue(static_cast<int>(selected));
            }
        }
        event->definir("value", eventValue);
        event->definir("checked", Value::fromBoolean(choiceElement(*element) && attributeFlag(*element, "checked")));
        event->definir("keyCode", Value::fromNumber(static_cast<double>(key)));
        try
        {
            found->second(Value::fromObject(event));
        }
        catch (...)
        {
            state.failure = std::current_exception();
            PostMessageW(GetAncestor(handle, GA_ROOT), WM_CLOSE, 0, 0);
        }
    }

    void refreshVisuals(HWND window, WindowState &state)
    {
        state.styleCache.clear();
        for (auto &item : state.controls)
        {
            const auto style = elementStyle(*item.element, state);
            applyControlStyle(item, style, state);
            const auto *visibility = property(style, "visibilidade");
            const bool hidden = attributeFlag(*item.element, "hidden") || displayNone(style) ||
                                (visibility && (visibility->texto == "hidden" || visibility->texto == "oculto"));
            ShowWindow(item.handle, hidden ? SW_HIDE : SW_SHOWNOACTIVATE);
            InvalidateRect(item.handle, nullptr, TRUE);
            RedrawWindow(item.handle, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
        }
        layout(window, state);
    }

    void configurePreview(WindowState &state, bool rebuild)
    {
        if (!state.ready)
            return;
        RECT area{};
        GetClientRect(state.host, &area);
        state.viewport.resizeHost(area.right, area.bottom);
        state.logicalWidth = state.viewport.width;
        state.logicalHeight = state.viewport.height;
        state.previewScale = state.viewport.scale;
        state.background = state.preview.defaultBackground ? RGB(255, 255, 255) : RGB(36, 37, 42);
        if (!SetWindowPos(state.documentWindow, nullptr, state.viewport.x, state.viewport.y, state.viewport.physicalWidth, state.viewport.physicalHeight,
                          SWP_NOZORDER | SWP_NOACTIVATE))
            throw std::runtime_error("UIViewportError: nao foi possivel posicionar o documento na janela host.");
        if (rebuild)
        {
            state.rebuilding = true;
            for (auto &control : state.controls)
            {
                const auto type = control.element->elementType;
                if (type == "input" || type == "textarea")
                {
                    const int count = GetWindowTextLengthW(control.handle);
                    std::wstring value(static_cast<size_t>(count) + 1, L'\0');
                    GetWindowTextW(control.handle, value.data(), count + 1);
                    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), count, nullptr, 0, nullptr, nullptr);
                    std::string text(static_cast<size_t>(size), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, value.data(), count, text.data(), size, nullptr, nullptr);
                    control.element->attributes["value"] = Value::fromString(text);
                }
                if (type == "select")
                {
                    const bool multiple = attributeFlag(*control.element, "multiple");
                    const auto selected = SendMessageW(control.handle, CB_GETCURSEL, 0, 0);
                    for (size_t i = 0; i < control.options.size(); ++i)
                        control.options[i]->attributes["selected"] = Value::fromBoolean(multiple ? SendMessageW(control.handle, LB_GETSEL, i, 0) > 0 : selected == static_cast<LRESULT>(i));
                }
                if (IsWindow(control.handle))
                    DestroyWindow(control.handle);
                if (control.font)
                    DeleteObject(control.font);
                if (control.brush)
                    DeleteObject(control.brush);
            }
            state.controls.clear();
            state.controlIndex.clear();
            state.parents.clear();
            state.styleCache.clear();
            state.document.setAutomaticBody(state.preview.automaticBody);
            state.root = state.document.root;
            const auto parents = [&](const auto &self, const std::shared_ptr<UIElement> &element) -> void
            {
                for (const auto &child : element->children)
                {
                    state.parents[child.get()] = element.get();
                    self(self, child);
                }
            };
            parents(parents, state.root);
            addControl(state.documentWindow, state.root, state);
            state.rebuilding = false;
        }
        refreshVisuals(state.documentWindow, state);
        RedrawWindow(state.host, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    LRESULT CALLBACK elementProc(HWND handle, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR data)
    {
        auto &state = *reinterpret_cast<WindowState *>(data);
        if (state.rebuilding)
            return DefSubclassProc(handle, message, wparam, lparam);
        const auto control = std::find_if(state.controls.begin(), state.controls.end(), [&](const auto &item)
                                          { return item.handle == handle; });
        if (control == state.controls.end())
            return DefSubclassProc(handle, message, wparam, lparam);
        const auto element = control->element;
        // BS_OWNERDRAW preserves our styling, but the Windows button class does
        // not maintain a checkbox/radio check state for that style. Expose the
        // actual UI model through the standard button messages instead.
        if (choiceElement(*element))
        {
            if (message == BM_GETCHECK)
                return attributeFlag(*element, "checked") ? BST_CHECKED : BST_UNCHECKED;
            if (message == BM_GETSTATE)
                return (DefSubclassProc(handle, message, wparam, lparam) & ~(BST_CHECKED | BST_INDETERMINATE)) |
                       (attributeFlag(*element, "checked") ? BST_CHECKED : BST_UNCHECKED);
        }
        auto &flags = state.states[element.get()];
        bool changed = false;
        const auto set = [&](const char *name, bool enabled)
        { if (enabled) return flags.insert(name).second; return flags.erase(name) != 0; };
        try
        {
            if (choiceElement(*element) && message == BM_SETCHECK)
            {
                const bool checked = wparam != BST_UNCHECKED;
                if (attributeFlag(*element, "checked") != checked)
                {
                    element->attributes["checked"] = Value::fromBoolean(checked);
                    state.styleCache.clear();
                    if (state.ready)
                        refreshVisuals(state.documentWindow, state);
                    else
                        InvalidateRect(handle, nullptr, TRUE);
                }
                return 0;
            }
            if (message == WM_MOUSEMOVE && set("hover", true))
            {
                TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_LEAVE, handle, 0};
                TrackMouseEvent(&tracking);
                changed = true;
                emitEvent(state, element, handle, "mouseenter");
            }
            if (message == WM_MOUSELEAVE)
            {
                changed = set("hover", false);
                emitEvent(state, element, handle, "mouseleave");
            }
            if (message == WM_LBUTTONDOWN)
                changed = set("ativo", true);
            if (message == WM_LBUTTONUP || message == WM_CAPTURECHANGED)
                changed = set("ativo", false);
            if (message == WM_SETFOCUS)
            {
                changed = set("foco", true);
                emitEvent(state, element, handle, "focus");
            }
            if (message == WM_KILLFOCUS)
            {
                changed = set("foco", false);
                emitEvent(state, element, handle, "blur");
            }
            if (message == WM_KEYDOWN || message == WM_KEYUP)
                emitEvent(state, element, handle, message == WM_KEYDOWN ? "keydown" : "keyup", wparam);
            if (message == WM_SETCURSOR)
            {
                const auto style = elementStyle(*element, state);
                if (const auto *cursor = property(style, "cursor"))
                {
                    const auto type = cursor->texto == "pointer" || cursor->texto == "ponteiro" ? 32649 : cursor->texto == "text" ? 32513
                                                                                                                                  : 32512;
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(type)));
                    return TRUE;
                }
            }
            if (changed)
                refreshVisuals(GetAncestor(handle, GA_ROOT), state);
        }
        catch (...)
        {
            state.failure = std::current_exception();
            PostMessageW(GetAncestor(handle, GA_ROOT), WM_CLOSE, 0, 0);
        }
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(handle, elementProc, id);
        if (message == WM_NCPAINT)
        {
            const LRESULT result = DefSubclassProc(handle, message, wparam, lparam);
            const auto type = element->elementType;
            if (type == "input" || type == "textarea" || type == "select")
            {
                HDC dc = GetWindowDC(handle);
                RECT bounds{};
                GetWindowRect(handle, &bounds);
                if (dc && control->borderWidth > 0)
                {
                    HPEN pen = CreatePen(PS_SOLID, std::max(1, control->borderWidth), control->borderColor);
                    HGDIOBJ oldPen = SelectObject(dc, pen);
                    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
                    Rectangle(dc, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top);
                    SelectObject(dc, oldBrush);
                    SelectObject(dc, oldPen);
                    DeleteObject(pen);
                }
                if (dc)
                    ReleaseDC(handle, dc);
            }
            return result;
        }
        return DefSubclassProc(handle, message, wparam, lparam);
    }

    void applyRadius(HWND window, int radius)
    {
        if (radius <= 0 || IsZoomed(window))
        {
            SetWindowRgn(window, nullptr, TRUE);
            return;
        }
        RECT outer{};
        GetWindowRect(window, &outer);
        HRGN region = CreateRoundRectRgn(0, 0, outer.right - outer.left + 1, outer.bottom - outer.top + 1, radius * 2, radius * 2);
        if (region && !SetWindowRgn(window, region, TRUE))
            DeleteObject(region);
    }

    LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
    {
        auto *state = reinterpret_cast<WindowState *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            auto *create = reinterpret_cast<CREATESTRUCTW *>(lparam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
            return DefWindowProcW(window, message, wparam, lparam);
        }
        if (state && message == WM_ERASEBKGND)
        {
            RECT area{};
            GetClientRect(window, &area);
            FillRect(reinterpret_cast<HDC>(wparam), &area, window == state->documentWindow && state->preview.defaultBackground ? state->brush : state->hostBrush);
            return 1;
        }
        if (state && message == WM_PAINT)
        {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            RECT area{};
            GetClientRect(window, &area);
            FillRect(dc, &area, window == state->documentWindow && state->preview.defaultBackground ? state->brush : state->hostBrush);
            if (state->chrome && window == state->host)
                state->chrome->paintHost(dc);
            EndPaint(window, &paint);
            return 0;
        }
        if (state && (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN))
        {
            const HWND control = reinterpret_cast<HWND>(lparam);
            for (const Control &item : state->controls)
                if (item.handle == control)
                {
                    auto dc = reinterpret_cast<HDC>(wparam);
                    SetTextColor(dc, item.foreground);
                    const auto type = item.element->elementType;
                    if (type == "input" || type == "textarea" || type == "select")
                    {
                        SetBkMode(dc, OPAQUE);
                        SetBkColor(dc, item.backgroundColor);
                    }
                    else
                        SetBkMode(dc, TRANSPARENT);
                    return reinterpret_cast<LRESULT>(item.brush);
                }
        }
        if (state && state->chrome && window == state->host && message == WM_COMMAND)
        {
            try
            {
                if (state->chrome->command(wparam, lparam))
                    return 0;
            }
            catch (...)
            {
                state->failure = std::current_exception();
                PostMessageW(window, WM_CLOSE, 0, 0);
                return 0;
            }
        }
        if (state && state->rebuilding && message == WM_COMMAND)
            return 0;
        if (state && message == WM_COMMAND && lparam)
        {
            const HWND handle = reinterpret_cast<HWND>(lparam);
            for (const auto &item : state->controls)
                if (item.handle == handle)
                {
                    const auto kind = UIElements::require(item.element->elementType).renderer;
                    const auto notification = HIWORD(wparam);
                    if ((kind == UIElements::Renderer::Button || kind == UIElements::Renderer::Choice || kind == UIElements::Renderer::Text) && notification == BN_CLICKED)
                    {
                        if (kind == UIElements::Renderer::Choice)
                        {
                            if (item.element->elementType == "radio")
                            {
                                SendMessageW(handle, BM_SETCHECK, BST_CHECKED, 0);
                                const UIElement *parent = state->parents.count(item.element.get()) ? state->parents.at(item.element.get()) : nullptr;
                                for (auto &other : state->controls)
                                {
                                    if (other.element->elementType == "radio" && other.handle != handle)
                                    {
                                        const UIElement *otherParent = state->parents.count(other.element.get()) ? state->parents.at(other.element.get()) : nullptr;
                                        if (otherParent == parent)
                                        {
                                            SendMessageW(other.handle, BM_SETCHECK, BST_UNCHECKED, 0);
                                            InvalidateRect(other.handle, nullptr, TRUE);
                                        }
                                    }
                                }
                            }
                            else
                            {
                                const bool wasChecked = SendMessageW(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
                                SendMessageW(handle, BM_SETCHECK, wasChecked ? BST_UNCHECKED : BST_CHECKED, 0);
                            }
                            InvalidateRect(handle, nullptr, TRUE);
                            emitEvent(*state, item.element, handle, "change");
                        }
                        emitEvent(*state, item.element, handle, "click");
                        if (attributeText(*item.element, "type") == "submit")
                        {
                            const UIElement *parent = item.element.get();
                            while (state->parents.count(parent))
                            {
                                parent = state->parents.at(parent);
                                if (parent->elementType == "form")
                                {
                                    emitEvent(*state, std::shared_ptr<UIElement>(state->root, const_cast<UIElement *>(parent)), handle, "submit");
                                    break;
                                }
                            }
                        }
                    }
                    if (kind == UIElements::Renderer::Edit && notification == EN_CHANGE)
                    {
                        emitEvent(*state, item.element, handle, "input");
                        emitEvent(*state, item.element, handle, "change");
                    }
                    if (kind == UIElements::Renderer::Select && (notification == CBN_SELCHANGE || notification == LBN_SELCHANGE))
                        emitEvent(*state, item.element, handle, "change");
                    if (kind == UIElements::Renderer::Choice)
                        refreshVisuals(window, *state);
                    return 0;
                }
        }
        if (state && message == WM_MEASUREITEM)
        {
            auto *measure = reinterpret_cast<MEASUREITEMSTRUCT *>(lparam);
            if (measure && measure->CtlType == ODT_COMBOBOX)
            {
                const auto combo = std::find_if(state->controls.begin(), state->controls.end(), [](const Control &item)
                                                { return item.element->elementType == "select" && !attributeFlag(*item.element, "multiple"); });
                const int logicalHeight = combo != state->controls.end() ? UIDefaultStyles::contentHeight("select", state->rootFont) : 22;
                measure->itemHeight = static_cast<UINT>(std::max(1, static_cast<int>(std::lround(logicalHeight * state->previewScale))));
                return TRUE;
            }
        }
        if (state && message == WM_DRAWITEM)
        {
            auto *draw = reinterpret_cast<DRAWITEMSTRUCT *>(lparam);
            if (state->chrome && state->chrome->drawTrigger(*draw))
                return TRUE;
            for (Control &item : state->controls)
                if (item.handle == draw->hwndItem)
                {
                    RECT area = draw->rcItem;
                    if (item.element->elementType == "select" && !attributeFlag(*item.element, "multiple"))
                    {
                        const int index = draw->itemID == static_cast<UINT>(-1)
                                              ? static_cast<int>(SendMessageW(item.handle, CB_GETCURSEL, 0, 0))
                                              : static_cast<int>(draw->itemID);
                        const bool selected = (draw->itemState & ODS_SELECTED) != 0;
                        COLORREF background = selected ? item.accentColor : item.backgroundColor;
                        COLORREF foreground = selected ? RGB(255, 255, 255) : item.foreground;
                        if (index >= 0 && static_cast<size_t>(index) < item.optionStyles.size())
                        {
                            const auto &optionStyle = item.optionStyles[static_cast<size_t>(index)];
                            if (const auto *value = property(optionStyle, "fundo"))
                                background = color(*value, "fundo");
                            if (const auto *value = property(optionStyle, "cor"))
                                foreground = color(*value, "cor");
                        }
                        HBRUSH brush = CreateSolidBrush(background);
                        FillRect(draw->hDC, &area, brush);
                        DeleteObject(brush);
                        HGDIOBJ oldFont = SelectObject(draw->hDC, item.font);
                        SetBkMode(draw->hDC, TRANSPARENT);
                        SetTextColor(draw->hDC, foreground);
                        std::wstring label;
                        if (index >= 0 && static_cast<size_t>(index) < item.options.size())
                        {
                            const auto &option = *item.options[static_cast<size_t>(index)];
                            const auto value = option.attributes.find("value");
                            const auto optionLabel = attributeText(option, "label");
                            label = wide(!optionLabel.empty() ? optionLabel : !option.text.empty()           ? option.text
                                                                          : value != option.attributes.end() ? value->second.toString()
                                                                                                             : std::string{});
                        }
                        area.left += static_cast<LONG>(std::lround(10 * state->previewScale));
                        area.right -= static_cast<LONG>(std::lround(28 * state->previewScale));
                        DrawTextW(draw->hDC, label.c_str(), -1, &area, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                        SelectObject(draw->hDC, oldFont);
                        return TRUE;
                    }
                    if (item.image)
                    {
                        FillRect(draw->hDC, &area, item.brush);
                        const auto &rgba = item.image->rgba();
                        if (item.bitmapPixels.empty() || item.bitmapBackground != item.backgroundColor)
                        {
                            item.bitmapPixels.resize(rgba.size());
                            auto &bgra = item.bitmapPixels;
                            for (size_t index = 0; index < rgba.size(); index += 4)
                            {
                                const unsigned alpha = rgba[index + 3];
                                bgra[index] = (rgba[index + 2] * alpha + GetBValue(item.backgroundColor) * (255 - alpha)) / 255;
                                bgra[index + 1] = (rgba[index + 1] * alpha + GetGValue(item.backgroundColor) * (255 - alpha)) / 255;
                                bgra[index + 2] = (rgba[index] * alpha + GetRValue(item.backgroundColor) * (255 - alpha)) / 255;
                                bgra[index + 3] = 255;
                            }
                            item.bitmapBackground = item.backgroundColor;
                        }
                        BITMAPINFO bitmap{};
                        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                        bitmap.bmiHeader.biWidth = item.image->width();
                        bitmap.bmiHeader.biHeight = -item.image->height();
                        bitmap.bmiHeader.biPlanes = 1;
                        bitmap.bmiHeader.biBitCount = 32;
                        bitmap.bmiHeader.biCompression = BI_RGB;
                        SetStretchBltMode(draw->hDC, HALFTONE);
                        StretchDIBits(draw->hDC, area.left, area.top, area.right - area.left, area.bottom - area.top,
                                      0, 0, item.image->width(), item.image->height(), item.bitmapPixels.data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
                        return TRUE;
                    }
                    const int radius = std::max(0, item.radius);
                    HPEN pen = item.borderWidth > 0
                                   ? CreatePen(PS_SOLID, std::max(1, item.borderWidth), item.borderColor)
                                   : static_cast<HPEN>(GetStockObject(NULL_PEN));
                    HGDIOBJ oldPen = SelectObject(draw->hDC, pen);
                    HGDIOBJ oldBrush = SelectObject(draw->hDC, item.brush);
                    if (radius > 0)
                        RoundRect(draw->hDC, area.left, area.top, area.right, area.bottom, radius * 2, radius * 2);
                    else
                        Rectangle(draw->hDC, area.left, area.top, area.right, area.bottom);
                    HGDIOBJ oldFont = SelectObject(draw->hDC, item.font);
                    SetBkMode(draw->hDC, TRANSPARENT);
                    SetTextColor(draw->hDC, item.foreground);
                    wchar_t label[512]{};
                    GetWindowTextW(item.handle, label, 512);
                    const bool choice = choiceElement(*item.element);
                    if (choice)
                    {
                        const bool checked = attributeFlag(*item.element, "checked");
                        const bool toggle = item.element->elementType == "switch";
                        const bool radio = item.element->elementType == "radio";
                        const auto scaled = [&](int value)
                        { return std::max(1, static_cast<int>(std::lround(value * state->previewScale))); };
                        const int unit = scaled(1);
                        const int height = std::max(4, std::min(static_cast<int>(area.bottom - area.top), scaled(16)));
                        const int width = std::max(height, scaled(toggle ? 30 : 16));
                        RECT indicator{area.left + (toggle ? 0 : scaled(4)), area.top + (area.bottom - area.top - height) / 2, 0, 0};
                        indicator.right = indicator.left + width;
                        indicator.bottom = indicator.top + height;
                        HPEN markerPen = CreatePen(PS_SOLID, std::max(1, unit), item.foreground);
                        HBRUSH markerBrush = CreateSolidBrush(toggle ? (checked ? item.foreground : item.borderColor) : item.backgroundColor);
                        HGDIOBJ previousPen = SelectObject(draw->hDC, markerPen);
                        HGDIOBJ previousBrush = SelectObject(draw->hDC, markerBrush);
                        if (toggle)
                            RoundRect(draw->hDC, indicator.left, indicator.top, indicator.right, indicator.bottom, height, height);
                        else if (radio)
                            Ellipse(draw->hDC, indicator.left, indicator.top, indicator.right, indicator.bottom);
                        else
                            RoundRect(draw->hDC, indicator.left, indicator.top, indicator.right, indicator.bottom, scaled(3), scaled(3));
                        if (toggle || (radio && checked))
                        {
                            const int inset = scaled(toggle ? 2 : 4);
                            const int diameter = std::max(2, height - 2 * inset);
                            const int left = toggle && checked ? indicator.right - inset - diameter : indicator.left + inset;
                            HBRUSH dot = CreateSolidBrush(toggle && checked ? item.backgroundColor : item.foreground);
                            SelectObject(draw->hDC, dot);
                            Ellipse(draw->hDC, left, indicator.top + inset, left + diameter, indicator.top + inset + diameter);
                            SelectObject(draw->hDC, markerBrush);
                            DeleteObject(dot);
                        }
                        else if (checked)
                        {
                            MoveToEx(draw->hDC, indicator.left + scaled(3), indicator.top + height / 2, nullptr);
                            LineTo(draw->hDC, indicator.left + width / 2 - unit, indicator.bottom - scaled(3));
                            LineTo(draw->hDC, indicator.right - scaled(3), indicator.top + scaled(3));
                        }
                        SelectObject(draw->hDC, previousBrush);
                        SelectObject(draw->hDC, previousPen);
                        DeleteObject(markerBrush);
                        DeleteObject(markerPen);
                        area.left = indicator.right + scaled(toggle ? 8 : 4);
                    }
                    if (label[0])
                        DrawTextW(draw->hDC, label, -1, &area, (choice ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    SelectObject(draw->hDC, oldBrush);
                    SelectObject(draw->hDC, oldPen);
                    SelectObject(draw->hDC, oldFont);
                    if (item.borderWidth > 0)
                        DeleteObject(pen);
                    return TRUE;
                }
        }
        if (state && message == WM_MOVE && window == state->host && state->chrome)
            state->chrome->place();
        if (state && message == WM_SIZE)
        {
            if (state->ready && window == state->host)
                try
                {
                    applyRadius(window, state->radius);
                    configurePreview(*state, false);
                }
                catch (...)
                {
                    state->failure = std::current_exception();
                    PostMessageW(window, WM_CLOSE, 0, 0);
                }
            return 0;
        }
        if (message == WM_DESTROY)
        {
            // Do not leave WM_QUIT in the interpreter thread: another window may
            // open after this one, including after a caught renderer failure.
            return 0;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }

    class WindowsRenderer final : public UIRenderer
    {
    public:
        void close() override { if (!RuntimePreview::send(RuntimePreview::Action::Close)) throw std::runtime_error("UIRendererError: janela Win32 nao esta aberta."); }
        void open(const UIWindowSpec &spec) override
        {
            INITCOMMONCONTROLSEX commonControls{sizeof(INITCOMMONCONTROLSEX), ICC_PROGRESS_CLASS};
            if (!InitCommonControlsEx(&commonControls))
                throw std::runtime_error("UIRendererError: controles comuns do Windows indisponiveis.");
            WindowState state;
            state.document = UIDocument::create(spec.root);
            state.root = state.document.root;
            state.sheet = spec.sheet;
            state.legacyStyle = spec.style;
            validateNativeStyle(spec.style);
            const auto parents = [&](const auto &self, const std::shared_ptr<UIElement> &element) -> void
            {
                for (const auto &child : element->children)
                {
                    state.parents[child.get()] = element.get();
                    self(self, child);
                }
            };
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const Viewport desktop{work.right - work.left, work.bottom - work.top};
            int width = spec.development ? 1000 : 800, height = spec.development ? 760 : 600;
            const bool fixed = spec.device != UIDevice::Unspecified || spec.viewportWidth || spec.viewportHeight;
            if (fixed)
            {
                const auto preset = UIDevices::preset(spec.device);
                state.viewport.select(spec.device, spec.viewportWidth.value_or(preset.width), spec.viewportHeight.value_or(preset.height));
                state.viewport.orient(spec.orientation == UIOrientation::Auto ? preset.orientation : spec.orientation);
                state.viewport.fit = true;
                if (!spec.development)
                {
                    width = state.viewport.width;
                    height = state.viewport.height;
                    state.viewport.automatic = true;
                    state.viewport.fit = false;
                }
            }
            int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
            if (spec.style)
            {
                if (auto v = property(spec.style, "largura"))
                    width = pixels(*v, desktop.width, desktop, rootFontSize, "largura");
                if (auto v = property(spec.style, "altura"))
                    height = pixels(*v, desktop.height, desktop, rootFontSize, "altura");
                if (auto v = property(spec.style, "tamanhoFonte"))
                    state.rootFont = pixels(*v, rootFontSize, desktop, rootFontSize, "tamanhoFonte");
                if (auto v = property(spec.style, "gap"))
                    state.gap = pixels(*v, width, desktop, state.rootFont, "gap");
                if (auto v = property(spec.style, "raio"))
                    state.radius = pixels(*v, width, desktop, state.rootFont, "raio");
                if (auto v = property(spec.style, "esquerda"))
                    x = work.left + pixels(*v, desktop.width, desktop, state.rootFont, "esquerda");
                if (auto v = property(spec.style, "topo"))
                    y = work.top + pixels(*v, desktop.height, desktop, state.rootFont, "topo");
            }
            auto *previewSession = RuntimePreview::current();
            if (spec.development && previewSession)
                if (auto *saved = std::any_cast<PreviewPresentation>(&previewSession->presentation))
                {
                    state.viewport = saved->viewport;
                    state.preview = saved->settings;
                    width = saved->width;
                    height = saved->height;
                    x = saved->x;
                    y = saved->y;
                    state.document.setAutomaticBody(state.preview.automaticBody);
                }
            parents(parents, state.root);
            if (width < 200 || height < 150)
                throw std::runtime_error("UIStyleError: a janela exige largura >= 200 e altura >= 150 px.");
            width = std::min(width, std::max(200, static_cast<int>(desktop.width * 0.90)));
            height = std::min(height, std::max(150, static_cast<int>(desktop.height * 0.85)));
            state.viewport.resizeHost(width, height);
            state.logicalWidth = state.viewport.width;
            state.logicalHeight = state.viewport.height;
            state.previewScale = state.viewport.scale;
            state.brush = CreateSolidBrush(state.background);
            state.hostBrush = CreateSolidBrush(RGB(36, 37, 42));
            state.font = createFont(state.rootFont, FW_NORMAL, L"Segoe UI");
            static const wchar_t *className = L"JLScriptNativeUIWindowV1";
            static const bool registered = []
            {
                WNDCLASSEXW wc{};
                wc.cbSize = sizeof(wc);
                wc.lpfnWndProc = windowProc;
                wc.hInstance = GetModuleHandleW(nullptr);
                wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
                wc.lpszClassName = className;
                return RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
            }();
            if (!registered || !state.brush || !state.hostBrush || !state.font)
            {
                cleanup(state);
                throw std::runtime_error("UIRendererError: recursos graficos indisponiveis.");
            }
            std::string title = spec.title;
            if (spec.preview)
            {
                const auto identity = spec.applicationName.empty() ? spec.title : spec.applicationName;
                const auto platform = spec.platform == UIPlatform::Native ? UIDevices::name(spec.device) : UIDevices::platformName(spec.platform);
                title = identity + " — " + platform + " Preview";
                std::cout << "[ JLScript UI ]\n\nApp: " << identity << "\nDevice: " << UIDevices::name(spec.device)
                          << "\nPlatform: " << UIDevices::platformName(spec.platform) << "\nViewport: " << state.viewport.width << "x" << state.viewport.height
                          << "\nOrientation: " << UIDevices::orientationName(state.viewport.orientation) << "\n\nPreview iniciado.\n";
            }
            RECT rect{0, 0, width, height};
            AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
            state.host = CreateWindowExW(0, className, wide(title).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y,
                                         rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), &state);
            if (!state.host)
            {
                cleanup(state);
                throw std::runtime_error("UIRendererError: falha ao abrir a janela nativa.");
            }
            try
            {
                state.documentWindow = CreateWindowExW(WS_EX_CONTROLPARENT, className, L"JLScript Document", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                                                       state.viewport.x, state.viewport.y, state.viewport.physicalWidth, state.viewport.physicalHeight, state.host, nullptr, GetModuleHandleW(nullptr), &state);
                if (!state.documentWindow)
                    throw std::runtime_error("UIRendererError: falha ao criar o documento.");
                if (spec.style)
                    if (const auto *opacity = property(spec.style, "opacidade"))
                    {
                        SetWindowLongPtrW(state.host, GWL_EXSTYLE, GetWindowLongPtrW(state.host, GWL_EXSTYLE) | WS_EX_LAYERED);
                        SetLayeredWindowAttributes(state.host, 0, static_cast<BYTE>(std::lround(opacity->numero * 255)), LWA_ALPHA);
                    }
                addControl(state.documentWindow, state.root, state);
                if (spec.development)
                    state.chrome = std::make_unique<UIPreviewChrome>(state.host, state.documentWindow, state.viewport, state.preview, state.document.generatedBody, [&](bool rebuild)
                                                                     {
                            try { configurePreview(state,rebuild); }
                            catch (...) { state.failure=std::current_exception(); PostMessageW(state.host,WM_CLOSE,0,0); } }, previewSession ? std::function<void()>([&]
                                                                                                                 {
                            if (state.refreshRequested) return;
                            RECT client{},bounds{}; GetClientRect(state.host,&client); GetWindowRect(state.host,&bounds);
                            previewSession->presentation=PreviewPresentation{state.viewport,state.preview,
                                std::max(200,static_cast<int>(client.right)),std::max(150,static_cast<int>(client.bottom)),static_cast<int>(bounds.left),static_cast<int>(bounds.top)};
                            state.refreshRequested=true; PostMessageW(state.host,WM_CLOSE,0,0); })
                                                                                         : std::function<void()>{});
                state.ready = true;
                configurePreview(state, false);
                ShowWindow(state.host, SW_SHOW);
                UpdateWindow(state.host);
                for (const auto &item : state.controls)
                    if (attributeFlag(*item.element, "autofocus"))
                    {
                        SetFocus(item.handle);
                        break;
                    }
                MSG message{};
                RuntimePreview::Attachment previewControl([&](RuntimePreview::Action action)
                                                          {
                    if(action==RuntimePreview::Action::Reset) {
                        state.viewport.reset();state.preview={};configurePreview(state,true);
                    } else {
                        if(action==RuntimePreview::Action::Reload && previewSession) {
                            RECT client{},bounds{};GetClientRect(state.host,&client);GetWindowRect(state.host,&bounds);
                            previewSession->presentation=PreviewPresentation{state.viewport,state.preview,
                                static_cast<int>(client.right),static_cast<int>(client.bottom),static_cast<int>(bounds.left),static_cast<int>(bounds.top)};
                            state.refreshRequested=true;
                        }
                        PostMessageW(state.host,WM_CLOSE,0,0);
                    } });
                while (IsWindow(state.host))
                {
                    if (spec.development && RuntimePreview::host().service)
                        RuntimePreview::host().service();
                    if (TimeRuntime::paradaFoiSolicitada())
                    {
                        DestroyWindow(state.host);
                        break;
                    }
                    const auto ready = MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                    if (ready == WAIT_FAILED)
                        throw std::runtime_error("UIRendererError: falha no loop de eventos.");
                    if (ready == WAIT_TIMEOUT || !PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                        continue;
                    if (message.message == WM_QUIT)
                        break;
                    if (state.chrome && message.message == WM_KEYDOWN && message.wParam == 'D' &&
                        (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
                    {
                        state.chrome->toggle();
                        continue;
                    }
                    if (state.chrome && state.chrome->translate(message))
                        continue;
                    if (!IsDialogMessageW(state.host, &message))
                    {
                        TranslateMessage(&message);
                        DispatchMessageW(&message);
                    }
                }
            }
            catch (...)
            {
                state.rebuilding = true;
                if (IsWindow(state.host))
                    DestroyWindow(state.host);
                cleanup(state);
                throw;
            }
            state.rebuilding = true;
            if (IsWindow(state.host))
                DestroyWindow(state.host);
            cleanup(state);
            if (state.failure)
                std::rethrow_exception(state.failure);
            if (state.refreshRequested)
            {
                StyleRegistry::reset();
                throw RuntimePreview::ReloadRequested{};
            }
        }

    private:
        static void cleanup(WindowState &state)
        {
            state.chrome.reset();
            for (auto &control : state.controls)
            {
                if (control.font)
                    DeleteObject(control.font);
                if (control.brush)
                    DeleteObject(control.brush);
            }
            if (state.font)
                DeleteObject(state.font);
            if (state.brush)
                DeleteObject(state.brush);
            if (state.hostBrush)
                DeleteObject(state.hostBrush);
        }
    };
}

std::unique_ptr<UIRenderer> UIRenderer::create(UIBackend backend) {
    if (backend == UIBackend::Auto) {
        if (const char* configured = std::getenv("JLS_UI_RENDERER")) {
            const std::string value(configured);
            if (value == "win32" || value == "native") backend = UIBackend::Win32;
            else if (value == "web" || value == "webview2") backend = UIBackend::Web;
            else if (value != "auto" && !value.empty()) throw std::runtime_error("UIRendererError: JLS_UI_RENDERER deve ser auto/web/win32.");
        }
    }
    if (backend == UIBackend::Win32) return std::make_unique<WindowsRenderer>();
    std::string reason;
    if (UIWeb::webViewAvailable(reason)) return UIWeb::createWebViewRenderer();
    if (backend == UIBackend::Web) throw std::runtime_error("UIWebViewUnavailable: " + reason + ". Instale Microsoft Edge WebView2 Runtime ou selecione win32.");
    std::cerr << "[ JLScript UI ] WebView2 indisponivel (" << reason << "); usando fallback Win32 com capacidades limitadas.\n";
    return std::make_unique<WindowsRenderer>();
}
#else
std::unique_ptr<UIRenderer> UIRenderer::create(UIBackend) { throw std::runtime_error("UIRendererError: #ui V2 requer Windows; backend deste sistema ainda não existe."); }
#endif
