#include "std/ui/ui_renderer.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_registry.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <iostream>
#include <regex>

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

    struct Box
    {
        int x = 0, y = 0, width = 0, height = 0;
    };
    struct Viewport
    {
        int width = 0, height = 0;
    };

    double resolveLength(const Value &value, double basis, const Viewport &viewport, double fontSize,
                         const std::string &name)
    {
        if (value.tipo == ValueType::NUMBER)
            return value.numero;
        if (value.tipo == ValueType::STYLE_LENGTH)
        {
            switch (value.comprimento.unit)
            {
            case StyleUnit::PX:
                return value.comprimento.value;
            case StyleUnit::PERCENT:
                return basis * value.comprimento.value / 100.0;
            case StyleUnit::VH:
                return viewport.height * value.comprimento.value / 100.0;
            case StyleUnit::VW:
                return viewport.width * value.comprimento.value / 100.0;
            case StyleUnit::REM:
                return rootFontSize * value.comprimento.value;
            case StyleUnit::EM:
                return fontSize * value.comprimento.value;
            }
        }
        if (value.tipo == ValueType::STRING)
        {
            const std::string &text = value.texto;
            try
            {
                if (text.size() > 2 && text.substr(text.size() - 2) == "px")
                    return std::stod(text.substr(0, text.size() - 2));
                if (!text.empty() && text.back() == '%')
                    return basis * std::stod(text.substr(0, text.size() - 1)) / 100.0;
                if (text.size() > 2 && text.substr(text.size() - 2) == "vh")
                    return viewport.height * std::stod(text.substr(0, text.size() - 2)) / 100.0;
                if (text.size() > 2 && text.substr(text.size() - 2) == "vw")
                    return viewport.width * std::stod(text.substr(0, text.size() - 2)) / 100.0;
                if (text.size() > 3 && text.substr(text.size() - 3) == "rem")
                    return rootFontSize * std::stod(text.substr(0, text.size() - 3));
                if (text.size() > 2 && text.substr(text.size() - 2) == "em")
                    return fontSize * std::stod(text.substr(0, text.size() - 2));
            }
            catch (...)
            {
            }
        }
        throw std::runtime_error("UIStyleError: medida inválida em '" + name + "'.");
    }

    int pixels(const Value &value, double basis, const Viewport &viewport, double fontSize, const std::string &name)
    {
        const double result = resolveLength(value, basis, viewport, fontSize, name);
        if (!std::isfinite(result) || result < -16000 || result > 16000)
            throw std::runtime_error("UIStyleError: '" + name + "' excede o intervalo visual suportado.");
        return static_cast<int>(std::lround(result));
    }

    COLORREF color(const Value &value, const std::string &name)
    {
        if (value.tipo != ValueType::STRING)
            throw std::runtime_error("UIStyleError: '" + name + "' exige cor textual.");
        const std::string &s = value.texto;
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

    std::shared_ptr<StyleObject> elementStyle(const UIElement &element)
    {
        std::shared_ptr<StyleObject> direct;
        const auto found = element.attributes.find("style");
        if (found != element.attributes.end() && found->second.tipo == ValueType::NATIVE_OBJECT)
            direct = std::dynamic_pointer_cast<StyleObject>(found->second.nativo);
        auto resolved = StyleRegistry::resolve(element.elementType, attributeText(element, "class"),
                                               attributeText(element, "id"), direct);
        if (attributeFlag(element, "disabled"))
        {
            const Value *disabled = property(resolved, "desabilitado");
            if (disabled && disabled->tipo == ValueType::NATIVE_OBJECT)
            {
                auto state = std::dynamic_pointer_cast<StyleObject>(disabled->nativo);
                if (state)
                    resolved = StyleRegistry::compose(resolved, state);
            }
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
        COLORREF foreground = RGB(0, 0, 0);
        COLORREF backgroundColor = RGB(255, 255, 255);
        COLORREF borderColor = RGB(100, 100, 100);
        int borderWidth = 0;
        int radius = 0;
        int zIndex = 0;
        bool background = false;
    };

    struct WindowState
    {
        HBRUSH brush = nullptr;
        HFONT font = nullptr;
        COLORREF background = RGB(255, 255, 255);
        COLORREF foreground = RGB(0, 0, 0);
        int paddingTop = 20;
        int paddingRight = 20;
        int paddingBottom = 20;
        int paddingLeft = 20;
        int gap = 10;
        int radius = 0;
        int rootFont = 16;
        int logicalWidth = 800;
        int logicalHeight = 600;
        double previewScale = 1.0;
        std::shared_ptr<UIElement> root;
        std::vector<Control> controls;
        std::unordered_map<const UIElement *, size_t> controlIndex;
    };

    bool containerType(const std::string &type)
    {
        return type == "root" || type == "div" || type == "section" || type == "main" || type == "header" ||
               type == "html" || type == "body" || type == "footer" || type == "nav" || type == "aside" || type == "article" || type == "form" ||
               type == "ul" || type == "ol" || type == "table" || type == "thead" || type == "tbody" ||
               type == "tfoot" || type == "tr" || type == "figure" || type == "dl" || type == "fieldset" ||
               type == "details" || type == "dialog" || type == "card" || type == "row" || type == "column" ||
               type == "stack" || type == "tooltip";
    }

    int defaultHeight(const UIElement &element, int fontSize)
    {
        if (element.elementType == "h1")
            return fontSize * 3;
        if (element.elementType == "h2")
            return static_cast<int>(fontSize * 2.6);
        if (element.elementType == "h3")
            return static_cast<int>(fontSize * 2.3);
        if (element.elementType == "h4" || element.elementType == "h5" || element.elementType == "h6")
            return fontSize * 2;
        if (element.elementType == "textarea")
            return 90;
        if (element.elementType == "input" || element.elementType == "select")
            return 36;
        if (element.elementType == "button")
            return 42;
        if (element.elementType == "checkbox" || element.elementType == "radio")
            return 28;
        if (element.elementType == "progress" || element.elementType == "meter" || element.elementType == "switch")
            return 24;
        if (element.elementType == "hr" || element.elementType == "separator")
            return 2;
        if (element.elementType == "br")
            return std::max(8, fontSize);
        return std::max(28, fontSize * 2);
    }

    int fontWeight(const std::shared_ptr<StyleObject> &style, bool heading)
    {
        const Value *weight = property(style, "pesoFonte");
        if (!weight)
            return heading ? FW_BOLD : FW_NORMAL;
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

    void addControl(HWND parent, const std::shared_ptr<UIElement> &element, WindowState &state)
    {
        if (element->elementType == "root")
        {
            for (const auto &child : element->children)
                addControl(parent, child, state);
            return;
        }
        const auto style = elementStyle(*element);
        if (attributeFlag(*element, "hidden") || displayNone(style))
            return;
        if (element->elementType == "dialog" && !attributeFlag(*element, "open"))
            return;
        const bool container = containerType(element->elementType);
        const bool styledContainer = container && (property(style, "fundo") || property(style, "bordaLargura"));
        HWND handle = nullptr;
        DWORD flags = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
        const int tabIndex = static_cast<int>(std::lround(attributeNumber(*element, "tabIndex", -1)));
        if (tabIndex >= 0)
            flags |= WS_TABSTOP;
        if (property(style, "bordaLargura"))
            flags |= WS_BORDER;
        const std::wstring text = wide(element->text);
        if (styledContainer)
            handle = CreateWindowExW(0, L"STATIC", L"", flags | SS_NOTIFY, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        else if (!container)
        {
            const std::string &type = element->elementType;
            if (type == "button")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "checkbox" || type == "switch")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "radio")
                handle = CreateWindowExW(0, L"BUTTON", text.c_str(), flags | WS_TABSTOP | BS_AUTORADIOBUTTON, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            else if (type == "input" || type == "textarea")
            {
                DWORD edit = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
                if (type == "textarea")
                    edit = WS_TABSTOP | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL;
                if (attributeText(*element, "type") == "password")
                    edit |= ES_PASSWORD;
                handle = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(), flags | edit, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
            else if (type == "select")
            {
                if (attributeFlag(*element, "multiple"))
                    handle = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", flags | WS_TABSTOP | WS_VSCROLL | LBS_MULTIPLESEL, 0, 0, 1, 120, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
                else
                    handle = CreateWindowExW(0, L"COMBOBOX", L"", flags | WS_TABSTOP | CBS_DROPDOWNLIST, 0, 0, 1, 120, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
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
                handle = CreateWindowExW(0, L"STATIC", text.c_str(), flags | align, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
        }
        if (handle)
        {
            Control control;
            control.handle = handle;
            control.element = element;
            control.background = styledContainer;
            int fontSize = state.rootFont;
            const Viewport dummy{100, 100};
            if (const Value *value = property(style, "tamanhoFonte"))
                fontSize = pixels(*value, state.rootFont, dummy, state.rootFont, "tamanhoFonte");
            if (element->elementType.size() == 2 && element->elementType[0] == 'h')
                fontSize = std::max(fontSize, state.rootFont + (7 - (element->elementType[1] - '0')) * 3);
            const bool heading = element->elementType.size() == 2 && element->elementType[0] == 'h';
            const std::string &semantic = element->elementType;
            const bool semanticBold = semantic == "strong" || semantic == "b";
            const Value *fontStyle = property(style, "estiloFonte");
            const Value *decoration = property(style, "decoracao");
            const bool styledItalic = fontStyle && fontStyle->tipo == ValueType::STRING &&
                                      (fontStyle->texto == "italic" || fontStyle->texto == "italico");
            const bool styledUnderline = decoration && decoration->tipo == ValueType::STRING &&
                                         (decoration->texto == "underline" || decoration->texto == "sublinhado");
            const bool styledStrikeout = decoration && decoration->tipo == ValueType::STRING &&
                                         (decoration->texto == "line-through" || decoration->texto == "riscado");
            const bool semanticItalic = semantic == "em" || semantic == "i" || styledItalic;
            const bool semanticUnderline = semantic == "u" || semantic == "ins" || semantic == "link" || semantic == "a" || styledUnderline;
            const bool semanticStrikeout = semantic == "del" || styledStrikeout;
            const bool semanticCode = semantic == "pre" || semantic == "code" || semantic == "kbd" || semantic == "samp";
            control.font = createFont(static_cast<int>(std::lround(fontSize * state.previewScale)),
                                      semanticBold ? FW_BOLD : fontWeight(style, heading),
                                      semanticCode ? L"Consolas" : fontFamily(style),
                                      semanticItalic, semanticUnderline, semanticStrikeout);
            control.foreground = property(style, "cor") ? color(*property(style, "cor"), "cor") : state.foreground;
            control.backgroundColor = property(style, "fundo") ? color(*property(style, "fundo"), "fundo") : state.background;
            control.brush = CreateSolidBrush(control.backgroundColor);
            if (const Value *value = property(style, "bordaCor"))
                control.borderColor = color(*value, "bordaCor");
            if (const Value *value = property(style, "bordaLargura"))
                control.borderWidth = static_cast<int>(std::lround(pixels(*value, 100, dummy, fontSize, "bordaLargura") * state.previewScale));
            if (const Value *value = property(style, "raio"))
                control.radius = static_cast<int>(std::lround(pixels(*value, 100, dummy, fontSize, "raio") * state.previewScale));
            if (const Value *value = property(style, "zIndex"))
                control.zIndex = static_cast<int>(value->numero);
            SendMessageW(handle, WM_SETFONT, reinterpret_cast<WPARAM>(control.font), TRUE);
            if (attributeFlag(*element, "disabled"))
                EnableWindow(handle, FALSE);
            if (attributeFlag(*element, "hidden"))
                ShowWindow(handle, SW_HIDE);
            if ((element->elementType == "checkbox" || element->elementType == "radio" || element->elementType == "switch") && attributeFlag(*element, "checked"))
                SendMessageW(handle, BM_SETCHECK, BST_CHECKED, 0);
            if (element->elementType == "progress" || element->elementType == "meter")
            {
                const int minimum = static_cast<int>(std::lround(attributeNumber(*element, "min", 0)));
                const int maximum = static_cast<int>(std::lround(attributeNumber(*element, "max", 100)));
                const int value = static_cast<int>(std::lround(attributeNumber(*element, "value", minimum)));
                SendMessageW(handle, PBM_SETRANGE32, minimum, std::max(minimum + 1, maximum));
                SendMessageW(handle, PBM_SETPOS, std::clamp(value, minimum, std::max(minimum + 1, maximum)), 0);
                SendMessageW(handle, PBM_SETBARCOLOR, 0, control.backgroundColor);
            }
            const std::string accessibleLabel = attributeText(*element, "ariaLabel");
            if (!accessibleLabel.empty() && element->text.empty())
                SetWindowTextW(handle, wide(accessibleLabel).c_str());
            if (element->elementType == "select")
            {
                const bool multiple = attributeFlag(*element, "multiple");
                int optionIndex = 0;
                const auto addOption = [&](const std::shared_ptr<UIElement> &option)
                {
                    if (option->elementType != "option")
                        return;
                    const std::wstring optionText = wide(option->text);
                    SendMessageW(handle, multiple ? LB_ADDSTRING : CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(optionText.c_str()));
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
        }
        if (element->elementType != "select")
            for (const auto &child : element->children)
                if (element->elementType != "details" || attributeFlag(*element, "open") || child->elementType == "summary")
                    addControl(parent, child, state);
    }

    void roundControl(HWND handle, const Box &box, int radius)
    {
        if (!handle || radius <= 0)
            return;
        HRGN region = CreateRoundRectRgn(0, 0, box.width + 1, box.height + 1, radius * 2, radius * 2);
        if (region && !SetWindowRgn(handle, region, TRUE))
            DeleteObject(region);
    }

    int layoutElement(const std::shared_ptr<UIElement> &element, const Box &parent, int y,
                      WindowState &state, const Viewport &viewport,
                      const std::string &crossAlignment = "")
    {
        const auto style = elementStyle(*element);
        if (attributeFlag(*element, "hidden") || displayNone(style))
            return 0;
        if (element->elementType == "dialog" && !attributeFlag(*element, "open"))
            return 0;
        int fontSize = state.rootFont;
        if (const Value *value = property(style, "tamanhoFonte"))
            fontSize = pixels(*value, state.rootFont, viewport, state.rootFont, "tamanhoFonte");
        auto side = [&](const char *name)
        { const Value *value = property(style, name); return value ? pixels(*value, parent.width, viewport, fontSize, name) : 0; };
        const int marginTop = side("margemTopo"), marginRight = side("margemDireita"), marginBottom = side("margemBaixo"), marginLeft = side("margemEsquerda");
        const int paddingTop = side("paddingTopo"), paddingRight = side("paddingDireita"), paddingBottom = side("paddingBaixo"), paddingLeft = side("paddingEsquerda");
        const int gap = property(style, "gap") ? pixels(*property(style, "gap"), parent.width, viewport, fontSize, "gap") : state.gap;
        int width = std::max(1, parent.width - marginLeft - marginRight);
        if (const Value *value = property(style, "largura"))
            width = pixels(*value, parent.width, viewport, fontSize, "largura");
        if (const Value *value = property(style, "minLargura"))
            width = std::max(width, pixels(*value, parent.width, viewport, fontSize, "minLargura"));
        if (const Value *value = property(style, "maxLargura"))
            width = std::min(width, pixels(*value, parent.width, viewport, fontSize, "maxLargura"));
        int x = parent.x + marginLeft;
        if (crossAlignment == "center" || crossAlignment == "centro")
            x = parent.x + (parent.width - width) / 2 + marginLeft - marginRight;
        else if (crossAlignment == "end" || crossAlignment == "fim" ||
                 crossAlignment == "right" || crossAlignment == "direita")
            x = parent.x + parent.width - width - marginRight;
        int top = y + marginTop;
        bool positioned = false;
        bool fixed = false;
        bool outOfFlow = false;
        if (const Value *position = property(style, "posicao"))
            if (position->tipo == ValueType::STRING)
            {
                positioned = position->texto == "absolute" || position->texto == "absoluta" ||
                             position->texto == "relative" || position->texto == "relativa" ||
                             position->texto == "fixed" || position->texto == "fixa";
                fixed = position->texto == "fixed" || position->texto == "fixa";
                outOfFlow = fixed || position->texto == "absolute" || position->texto == "absoluta";
            }
        int height = 0;
        if (containerType(element->elementType))
        {
            int cursor = top + paddingTop;
            int contentHeight = 0;
            const Value *direction = property(style, "direcao");
            const bool horizontal = element->elementType == "tr" || element->elementType == "row" ||
                                    (direction && direction->tipo == ValueType::STRING &&
                                     (direction->texto == "row" || direction->texto == "linha" || direction->texto == "horizontal"));
            if (horizontal && !element->children.empty())
            {
                const int totalGap = gap * std::max(0, static_cast<int>(element->children.size()) - 1);
                const int cellWidth = std::max(1, (width - paddingLeft - paddingRight - totalGap) / static_cast<int>(element->children.size()));
                int maximum = 0;
                for (size_t i = 0; i < element->children.size(); ++i)
                {
                    const Box cellParent{x + paddingLeft + static_cast<int>(i) * (cellWidth + gap), cursor, cellWidth, parent.height};
                    maximum = std::max(maximum, layoutElement(element->children[i], cellParent, cursor, state, viewport));
                }
                contentHeight = maximum;
            }
            else
            {
                const Box content{x + paddingLeft, cursor, std::max(1, width - paddingLeft - paddingRight), parent.height};
                std::string childAlignment;
                if (const Value *alignment = property(style, "alinhar"))
                    if (alignment->tipo == ValueType::STRING)
                        childAlignment = alignment->texto;
                for (const auto &child : element->children)
                {
                    if (element->elementType == "details" && !attributeFlag(*element, "open") && child->elementType != "summary")
                        continue;
                    const int used = layoutElement(child, content, cursor, state, viewport, childAlignment);
                    if (used > 0)
                    {
                        cursor += used + gap;
                        contentHeight += used + gap;
                    }
                }
                if (contentHeight > 0)
                    contentHeight -= gap;
            }
            height = paddingTop + contentHeight + paddingBottom;
            if (height == 0)
                height = defaultHeight(*element, fontSize);
        }
        else
            height = defaultHeight(*element, fontSize);
        if (const Value *value = property(style, "alturaLinha"))
            height = std::max(height, pixels(*value, fontSize, viewport, fontSize, "alturaLinha"));
        if (const Value *value = property(style, "altura"))
            height = pixels(*value, parent.height, viewport, fontSize, "altura");
        if (const Value *value = property(style, "minAltura"))
            height = std::max(height, pixels(*value, parent.height, viewport, fontSize, "minAltura"));
        if (const Value *value = property(style, "maxAltura"))
            height = std::min(height, pixels(*value, parent.height, viewport, fontSize, "maxAltura"));
        if (positioned)
        {
            const Box anchor = fixed ? Box{0, 0, viewport.width, viewport.height} : parent;
            if (const Value *left = property(style, "esquerda"))
                x = anchor.x + pixels(*left, anchor.width, viewport, fontSize, "esquerda");
            else if (const Value *right = property(style, "direita"))
                x = anchor.x + anchor.width - width - pixels(*right, anchor.width, viewport, fontSize, "direita");
            if (const Value *offset = property(style, "topo"))
                top = anchor.y + pixels(*offset, anchor.height, viewport, fontSize, "topo");
            else if (const Value *bottom = property(style, "baixo"))
                top = anchor.y + anchor.height - height - pixels(*bottom, anchor.height, viewport, fontSize, "baixo");
        }
        const Box box{x, top, std::max(1, width), std::max(1, height)};
        const auto control = state.controlIndex.find(element.get());
        if (control != state.controlIndex.end())
        {
            Control &item = state.controls[control->second];
            const Box physical{
                static_cast<int>(std::lround(box.x * state.previewScale)),
                static_cast<int>(std::lround(box.y * state.previewScale)),
                std::max(1, static_cast<int>(std::lround(box.width * state.previewScale))),
                std::max(1, static_cast<int>(std::lround(box.height * state.previewScale)))};
            MoveWindow(item.handle, physical.x, physical.y, physical.width, physical.height, TRUE);
            roundControl(item.handle, physical, item.radius);
        }
        return outOfFlow ? 0 : marginTop + height + marginBottom;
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

    void layout(HWND window, WindowState &state)
    {
        (void)window;
        const Viewport viewport{state.logicalWidth, state.logicalHeight};
        const Box root{state.paddingLeft, state.paddingTop,
                       std::max(1, state.logicalWidth - state.paddingLeft - state.paddingRight),
                       std::max(1, state.logicalHeight - state.paddingTop - state.paddingBottom)};
        int y = root.y;
        for (const auto &child : state.root->children)
        {
            const int used = layoutElement(child, root, y, state, viewport);
            if (used > 0)
                y += used + state.gap;
        }
        applyZOrder(state);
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
            FillRect(reinterpret_cast<HDC>(wparam), &area, state->brush);
            return 1;
        }
        if (state && message == WM_PAINT)
        {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            RECT area{};
            GetClientRect(window, &area);
            FillRect(dc, &area, state->brush);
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
                    SetBkMode(dc, TRANSPARENT);
                    return reinterpret_cast<LRESULT>(item.brush);
                }
        }
        if (state && message == WM_DRAWITEM)
        {
            auto *draw = reinterpret_cast<DRAWITEMSTRUCT *>(lparam);
            for (const Control &item : state->controls)
                if (item.handle == draw->hwndItem)
                {
                    RECT area = draw->rcItem;
                    const int radius = std::max(0, item.radius);
                    HPEN pen = CreatePen(PS_SOLID, std::max(1, item.borderWidth), item.borderColor);
                    HGDIOBJ oldPen = SelectObject(draw->hDC, pen);
                    HGDIOBJ oldBrush = SelectObject(draw->hDC, item.brush);
                    if (radius > 0)
                        RoundRect(draw->hDC, area.left, area.top, area.right, area.bottom, radius * 2, radius * 2);
                    else
                        Rectangle(draw->hDC, area.left, area.top, area.right, area.bottom);
                    HGDIOBJ oldFont = SelectObject(draw->hDC, item.font);
                    SetBkMode(draw->hDC, TRANSPARENT);
                    SetTextColor(draw->hDC, IsWindowEnabled(item.handle) ? item.foreground : RGB(140, 140, 140));
                    wchar_t label[512]{};
                    GetWindowTextW(item.handle, label, 512);
                    DrawTextW(draw->hDC, label, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    if (draw->itemState & ODS_FOCUS)
                        DrawFocusRect(draw->hDC, &area);
                    SelectObject(draw->hDC, oldBrush);
                    SelectObject(draw->hDC, oldPen);
                    SelectObject(draw->hDC, oldFont);
                    DeleteObject(pen);
                    return TRUE;
                }
        }
        if (state && message == WM_SIZE)
        {
            applyRadius(window, state->radius);
            layout(window, *state);
            return 0;
        }
        if (message == WM_DESTROY)
        {
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }

    class WindowsRenderer final : public UIRenderer
    {
    public:
        void open(const UIWindowSpec &spec) override
        {
            INITCOMMONCONTROLSEX commonControls{sizeof(INITCOMMONCONTROLSEX), ICC_PROGRESS_CLASS};
            if (!InitCommonControlsEx(&commonControls))
                throw std::runtime_error("UIRendererError: controles comuns do Windows indisponíveis.");
            WindowState state;
            state.root = spec.root;
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const Viewport desktop{work.right - work.left, work.bottom - work.top};
            const bool configuredDevice = spec.device != UIDevice::Unspecified;
            const DevicePreset selected = UIDevices::preset(spec.device);
            int width = configuredDevice ? selected.width : 800;
            int height = configuredDevice ? selected.height : 600;
            if (spec.viewportWidth)
                width = *spec.viewportWidth;
            if (spec.viewportHeight)
                height = *spec.viewportHeight;
            UIOrientation orientation = spec.orientation == UIOrientation::Auto ? selected.orientation : spec.orientation;
            if (orientation == UIOrientation::Portrait && width > height)
                std::swap(width, height);
            if (orientation == UIOrientation::Landscape && height > width)
                std::swap(width, height);
            int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
            const Viewport logical{width, height};
            if (spec.style)
            {
                if (auto v = property(spec.style, "largura"))
                    width = pixels(*v, logical.width, logical, rootFontSize, "largura");
                if (auto v = property(spec.style, "altura"))
                    height = pixels(*v, logical.height, logical, rootFontSize, "altura");
                if (auto v = property(spec.style, "fundo"))
                    state.background = color(*v, "fundo");
                if (auto v = property(spec.style, "cor"))
                    state.foreground = color(*v, "cor");
                if (auto v = property(spec.style, "tamanhoFonte"))
                    state.rootFont = pixels(*v, rootFontSize, desktop, rootFontSize, "tamanhoFonte");
                if (auto v = property(spec.style, "paddingTopo"))
                    state.paddingTop = pixels(*v, height, desktop, state.rootFont, "paddingTopo");
                if (auto v = property(spec.style, "paddingDireita"))
                    state.paddingRight = pixels(*v, width, desktop, state.rootFont, "paddingDireita");
                if (auto v = property(spec.style, "paddingBaixo"))
                    state.paddingBottom = pixels(*v, height, desktop, state.rootFont, "paddingBaixo");
                if (auto v = property(spec.style, "paddingEsquerda"))
                    state.paddingLeft = pixels(*v, width, desktop, state.rootFont, "paddingEsquerda");
                if (auto v = property(spec.style, "gap"))
                    state.gap = pixels(*v, width, desktop, state.rootFont, "gap");
                if (auto v = property(spec.style, "raio"))
                    state.radius = pixels(*v, width, desktop, state.rootFont, "raio");
                if (auto v = property(spec.style, "esquerda"))
                    x = work.left + pixels(*v, desktop.width, desktop, state.rootFont, "esquerda");
                if (auto v = property(spec.style, "topo"))
                    y = work.top + pixels(*v, desktop.height, desktop, state.rootFont, "topo");
            }
            if (width < 200 || height < 150)
                throw std::runtime_error("UIStyleError: a janela exige largura >= 200 e altura >= 150 px.");
            state.logicalWidth = width;
            state.logicalHeight = height;
            const int maxPhysicalWidth = std::max(200, static_cast<int>(desktop.width * 0.90));
            const int maxPhysicalHeight = std::max(150, static_cast<int>(desktop.height * 0.85));
            state.previewScale = std::min({1.0, static_cast<double>(maxPhysicalWidth) / width,
                                           static_cast<double>(maxPhysicalHeight) / height});
            const int physicalWidth = std::max(1, static_cast<int>(std::lround(width * state.previewScale)));
            const int physicalHeight = std::max(1, static_cast<int>(std::lround(height * state.previewScale)));
            std::string displayTitle = spec.title;
            if (spec.preview)
            {
                const std::string identity = spec.applicationName.empty() ? spec.title : spec.applicationName;
                const std::string platform = spec.platform == UIPlatform::Native ? UIDevices::name(spec.device) : UIDevices::platformName(spec.platform);
                displayTitle = identity + " — " + platform + " Preview";
                std::cout << "[ JLScript UI ]\n\nApp: " << identity
                          << "\nDevice: " << UIDevices::name(spec.device)
                          << "\nPlatform: " << UIDevices::platformName(spec.platform)
                          << "\nViewport: " << width << "x" << height
                          << "\nOrientation: " << UIDevices::orientationName(orientation)
                          << "\n\nPreview iniciado.\n";
            }
            const std::wstring title = wide(displayTitle);
            state.brush = CreateSolidBrush(state.background);
            state.font = createFont(static_cast<int>(std::lround(state.rootFont * state.previewScale)), FW_NORMAL, L"Segoe UI");
            if (!state.brush || !state.font)
                throw std::runtime_error("UIRendererError: recursos gráficos indisponíveis.");
            static const wchar_t *className = L"JLScriptNativeUIWindowV1";
            static const bool registered = []
            { WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc); wc.lpfnWndProc=windowProc; wc.hInstance=GetModuleHandleW(nullptr); wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)); wc.lpszClassName=className; return RegisterClassExW(&wc)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS; }();
            if (!registered)
                throw std::runtime_error("UIRendererError: falha ao registrar a janela.");
            RECT rect{0, 0, physicalWidth, physicalHeight};
            AdjustWindowRectEx(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0);
            HWND window = CreateWindowExW(0, className, title.c_str(), WS_OVERLAPPEDWINDOW, x, y, rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), &state);
            if (!window)
                throw std::runtime_error("UIRendererError: falha ao abrir a janela nativa.");
            if (spec.style)
                if (const Value *opacity = property(spec.style, "opacidade"))
                {
                    const BYTE alpha = static_cast<BYTE>(std::lround(opacity->numero * 255.0));
                    SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_LAYERED);
                    SetLayeredWindowAttributes(window, 0, alpha, LWA_ALPHA);
                }
            try
            {
                addControl(window, spec.root, state);
                layout(window, state);
                ShowWindow(window, SW_SHOW);
                UpdateWindow(window);
                for (const Control &item : state.controls)
                    if (attributeFlag(*item.element, "autofocus"))
                    {
                        SetFocus(item.handle);
                        break;
                    }
                MSG message{};
                while (true)
                {
                    const BOOL result = GetMessageW(&message, nullptr, 0, 0);
                    if (result == 0)
                        break;
                    if (result == -1)
                        throw std::runtime_error("UIRendererError: falha no loop de eventos.");
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            catch (...)
            {
                if (IsWindow(window))
                    DestroyWindow(window);
                cleanup(state);
                throw;
            }
            if (IsWindow(window))
                DestroyWindow(window);
            cleanup(state);
        }

    private:
        static void cleanup(WindowState &state)
        {
            for (Control &control : state.controls)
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
        }
    };
}

std::unique_ptr<UIRenderer> UIRenderer::create() { return std::make_unique<WindowsRenderer>(); }
#else
std::unique_ptr<UIRenderer> UIRenderer::create() { throw std::runtime_error("UIRendererError: #ui V2 requer Windows; backend deste sistema ainda não existe."); }
#endif
