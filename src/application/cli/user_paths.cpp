#include "application/cli/user_paths.hpp"

#include <cstdlib>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
    fs::path environmentPath(const char* name)
    {
#ifdef _WIN32
        const std::string ascii(name);
        const std::wstring wideName(ascii.begin(), ascii.end());
        const DWORD length = GetEnvironmentVariableW(wideName.c_str(), nullptr, 0);
        if (!length) return {};
        std::wstring value(length, L'\0');
        const DWORD written = GetEnvironmentVariableW(wideName.c_str(), value.data(), length);
        if (!written || written >= length) return {};
        value.resize(written);
        return fs::path(value);
#else
        const char* value = std::getenv(name);
        return value && *value ? fs::u8path(value) : fs::path{};
#endif
    }
}

fs::path UserPaths::packageCache()
{
    if (const auto value = environmentPath("JLS_PACKAGE_CACHE"); !value.empty())
        return fs::absolute(value);
#ifdef _WIN32
    if (const auto value = environmentPath("LOCALAPPDATA"); !value.empty())
        return value / "JLScript" / "cache" / "packages";
#endif
    if (const auto value = environmentPath("HOME"); !value.empty())
        return value / ".jls" / "cache" / "packages";
    throw std::runtime_error("Nao foi possivel localizar cache de pacotes do usuario.");
}

namespace
{
    fs::path userHome()
    {
#ifdef _WIN32
        if (const auto value = environmentPath("USERPROFILE"); !value.empty())
            return value;
#endif
        if (const auto value = environmentPath("HOME"); !value.empty())
            return value;
        return fs::current_path();
    }
}

fs::path UserPaths::settings()
{
    if (const auto value = environmentPath("JLS_CONFIG_PATH"); !value.empty())
        return value;
    // Compatibilidade com as versoes que armazenavam configuracao da CLI no
    // mesmo arquivo da JLS AI.
    if (const auto value = environmentPath("JLS_AI_SETTINGS_PATH"); !value.empty())
        return value;
    return userHome() / ".jls" / "config.txt";
}

fs::path UserPaths::history()
{
    if (const auto value = environmentPath("JLS_HISTORY_PATH"); !value.empty())
        return value;
    return userHome() / ".jls" / "history";
}

fs::path UserPaths::updateCache()
{
    if (const auto value = environmentPath("JLS_UPDATE_CACHE_PATH"); !value.empty())
        return value;
#ifdef _WIN32
    if (const auto value = environmentPath("LOCALAPPDATA"); !value.empty())
        return value / "JLScript" / "cache" / "update.txt";
#endif
    return userHome() / ".jls" / "cache" / "update.txt";
}
