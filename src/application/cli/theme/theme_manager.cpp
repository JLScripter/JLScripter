#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/console_win32.hpp"

#include <cstdlib>

namespace
{
ThemeStyle g_temaAtual = ThemeStyle::Dark;
bool g_noColor = false;
bool g_forceAnsiChecked = false;

void verificarEnv()
{
    if (g_forceAnsiChecked) return;
    g_forceAnsiChecked = true;

    if (std::getenv("JLS_NO_COLOR") || std::getenv("NO_COLOR"))
    {
        g_noColor = true;
    }
    else if (!ConsoleWin32::suporteAnsi())
    {
        g_noColor = true;
    }
}
}

void ThemeManager::inicializar()
{
    verificarEnv();
}

void ThemeManager::setTema(ThemeStyle tema)
{
    g_temaAtual = tema;
    if (tema == ThemeStyle::Mono) g_noColor = true;
}

ThemeStyle ThemeManager::getTema()
{
    return g_temaAtual;
}

void ThemeManager::setNoColor(bool noColor)
{
    g_noColor = noColor;
}

bool ThemeManager::isNoColor()
{
    verificarEnv();
    return g_noColor || g_temaAtual == ThemeStyle::Mono;
}

std::string ThemeManager::cor(ColorToken token)
{
    if (isNoColor()) return "";

    if (g_temaAtual == ThemeStyle::Dark)
    {
        switch (token)
        {
        case ColorToken::Primary:   return "\033[1;36m"; // Bold Cyan
        case ColorToken::Secondary: return "\033[90m";   // Gray
        case ColorToken::Success:   return "\033[1;32m"; // Bold Green
        case ColorToken::Error:     return "\033[1;31m"; // Bold Red
        case ColorToken::Warning:   return "\033[1;33m"; // Bold Yellow
        case ColorToken::Info:      return "\033[1;34m"; // Bold Blue
        case ColorToken::Command:   return "\033[36m";   // Cyan
        case ColorToken::Prompt:    return "\033[1;35m"; // Bold Magenta
        case ColorToken::Title:     return "\033[1;97m"; // Bold Bright White
        case ColorToken::AI:        return "\033[1;35m"; // Bold Purple/Magenta
        case ColorToken::Dim:       return "\033[2m";    // Dimmed
        case ColorToken::Normal:
        default:                    return "\033[0m";    // Reset
        }
    }
    else if (g_temaAtual == ThemeStyle::Light)
    {
        switch (token)
        {
        case ColorToken::Primary:   return "\033[1;34m"; // Dark Blue
        case ColorToken::Secondary: return "\033[30m";   // Dark Gray
        case ColorToken::Success:   return "\033[32m";   // Dark Green
        case ColorToken::Error:     return "\033[31m";   // Dark Red
        case ColorToken::Warning:   return "\033[33m";   // Dark Yellow
        case ColorToken::Info:      return "\033[36m";   // Cyan
        case ColorToken::Command:   return "\033[34m";   // Blue
        case ColorToken::Prompt:    return "\033[1;35m"; // Magenta
        case ColorToken::Title:     return "\033[1;30m"; // Bold Dark Text
        case ColorToken::AI:        return "\033[1;35m"; // Purple
        case ColorToken::Dim:       return "\033[90m";   // Gray
        case ColorToken::Normal:
        default:                    return "\033[0m";    // Reset
        }
    }

    return "";
}

std::string ThemeManager::aplicar(ColorToken token, const std::string& texto)
{
    if (isNoColor()) return texto;
    return cor(token) + texto + cor(ColorToken::Normal);
}

std::string ThemeManager::simbolo(ColorToken token)
{
    switch (token)
    {
    case ColorToken::Success:   return "✓";
    case ColorToken::Error:     return "✗";
    case ColorToken::Warning:   return "⚠";
    case ColorToken::Info:      return "ℹ";
    case ColorToken::AI:        return "[JLS_AI]";
    default:                    return "";
    }
}
