#include "application/cli/user_paths.hpp"

#include <cstdlib>
#include <stdexcept>

namespace fs = std::filesystem;

fs::path UserPaths::packageCache()
{
    if (const char* value = std::getenv("JLS_PACKAGE_CACHE"))
        if (*value) return fs::absolute(fs::u8path(value));
#ifdef _WIN32
    if (const char* value = std::getenv("LOCALAPPDATA"))
        if (*value) return fs::u8path(value) / "JLScript" / "cache" / "packages";
#endif
    if (const char* value = std::getenv("HOME"))
        if (*value) return fs::u8path(value) / ".jls" / "cache" / "packages";
    throw std::runtime_error("Nao foi possivel localizar cache de pacotes do usuario.");
}

namespace
{
    fs::path userHome()
    {
#ifdef _WIN32
        if (const char *value = std::getenv("USERPROFILE"))
            if (*value != '\0')
                return fs::u8path(value);
#endif
        if (const char *value = std::getenv("HOME"))
            if (*value != '\0')
                return fs::u8path(value);
        return fs::current_path();
    }
}

fs::path UserPaths::settings()
{
    if (const char *value = std::getenv("JLS_CONFIG_PATH"))
        if (*value != '\0')
            return fs::u8path(value);
    // Compatibilidade com as versoes que armazenavam configuracao da CLI no
    // mesmo arquivo da JLS AI.
    if (const char *value = std::getenv("JLS_AI_SETTINGS_PATH"))
        if (*value != '\0')
            return fs::u8path(value);
    return userHome() / ".jls" / "config.txt";
}

fs::path UserPaths::history()
{
    if (const char *value = std::getenv("JLS_HISTORY_PATH"))
        if (*value != '\0')
            return fs::u8path(value);
    return userHome() / ".jls" / "history";
}

fs::path UserPaths::updateCache()
{
    if (const char *value = std::getenv("JLS_UPDATE_CACHE_PATH"))
        if (*value != '\0')
            return fs::u8path(value);
#ifdef _WIN32
    if (const char *value = std::getenv("LOCALAPPDATA"))
        if (*value != '\0')
            return fs::u8path(value) / "JLScript" / "cache" / "update.txt";
#endif
    return userHome() / ".jls" / "cache" / "update.txt";
}
