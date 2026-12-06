#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/console_win32.hpp"
#include "std/style/style_renderer.hpp"

#include <cstdlib>

namespace
{
ThemeStyle g_temaAtual = ThemeStyle::Dark;
bool g_noColor = false;
bool g_configNoColor = false;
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

void atualizarRendererStyle()
{
    const bool environmentDisablesColor = std::getenv("JLS_NO_COLOR") || std::getenv("NO_COLOR");
    const bool terminalDisablesColor = !ConsoleWin32::suporteAnsi();
    setTerminalStyleOutputEnabled(!g_noColor && !g_configNoColor &&
                                  g_temaAtual != ThemeStyle::Mono &&
                                  !environmentDisablesColor && !terminalDisablesColor);
}

// The console may still be attaching when the first color is requested. One
// immediate retry keeps a cold start from silently disabling every color.
bool coresDisponiveis()
{
    if (!g_forceAnsiChecked)
        verificarEnv();
    if (!g_noColor)
        return true;
    if (std::getenv("JLS_NO_COLOR") || std::getenv("NO_COLOR"))
        return false;
    if (!ConsoleWin32::suporteAnsi())
        return false;
    g_noColor = false;
    return true;
}
}

void ThemeManager::inicializar()
{
    verificarEnv();
    atualizarRendererStyle();
}

void ThemeManager::setTema(ThemeStyle tema)
{
    g_temaAtual = tema;
    atualizarRendererStyle();
}

ThemeStyle ThemeManager::getTema()
{
    return g_temaAtual;
}

void ThemeManager::setNoColor(bool noColor)
{
    g_noColor = noColor;
    atualizarRendererStyle();
}

bool ThemeManager::isNoColor()
{
    verificarEnv();
    return g_noColor || g_configNoColor || g_temaAtual == ThemeStyle::Mono;
}

void ThemeManager::setConfiguredNoColor(bool noColor)
{
    g_configNoColor = noColor;
    atualizarRendererStyle();
}

std::string ThemeManager::cor(ColorToken token)
{
    if (isNoColor() || !coresDisponiveis()) return "";

    switch (token)
    {
        case ColorToken::Keyword: return "\033[1;35m"; // Bold Magenta
        case ColorToken::String: return "\033[32m";    // Green
        case ColorToken::Number: return "\033[33m";    // Yellow
        case ColorToken::Module: case ColorToken::Registry: return "\033[34m";
        case ColorToken::Path: return "\033[36m";
        case ColorToken::Muted: case ColorToken::Border: return "\033[90m"; // Bright black
        case ColorToken::Suggestion: return "\033[2m";
        case ColorToken::Selection: return "\033[7m";
        // Plain identifiers used to reset the whole SGR state, which produced
        // invisible text on some hosts. Restore the host default explicitly.
        case ColorToken::Identifier: case ColorToken::Status: case ColorToken::Normal:
            return g_temaAtual==ThemeStyle::Light ? "\033[0;30m" : "\033[0;97m";
        default: break;
    }

    if (g_temaAtual == ThemeStyle::Jls && (token==ColorToken::Prompt || token==ColorToken::Primary)) return "\033[1;31m";
    if (g_temaAtual == ThemeStyle::Dark || g_temaAtual == ThemeStyle::Jls)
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
        default:                    return "\033[0;97m"; // Host default (bright white)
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
        default:                    return "\033[0;30m"; // Host default (black)
        }
    }

    return g_temaAtual==ThemeStyle::Light ? "\033[0;30m" : "\033[0;97m";
}

std::string ThemeManager::aplicar(ColorToken token, const std::string& texto)
{
    if (isNoColor()) return texto;
    // "\033[0m" is only a bare reset: on hosts whose default foreground is dark
    // it erased the colored text. Always pair every sequence with a visible
    // foreground so output never loses its color halfway through.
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
