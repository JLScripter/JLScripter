#pragma once

#include <string>

enum class ThemeStyle
{
    Dark,
    Light,
    Mono,
    Jls
};

enum class ColorToken
{
    Normal,
    Primary,
    Secondary,
    Success,
    Error,
    Warning,
    Info,
    Command,
    Prompt,
    Title,
    AI,
    Dim,
    Keyword, String, Number, Identifier, Module, Path, Muted,
    Border, Suggestion, Selection, Status, Registry
};

class ThemeManager
{
public:
    static void inicializar();
    static void setTema(ThemeStyle tema);
    static ThemeStyle getTema();
    static void setNoColor(bool noColor);
    static void setConfiguredNoColor(bool noColor);
    static bool isNoColor();

    static std::string cor(ColorToken token);
    static std::string aplicar(ColorToken token, const std::string& texto);
    static std::string simbolo(ColorToken token);
};
