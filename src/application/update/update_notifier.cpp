#include "application/update/update_notifier.hpp"

#include "application/cli/config_manager.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/user_paths.hpp"
#include "jls_version.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
    constexpr std::int64_t intervalSeconds = 24 * 60 * 60;

    struct Cache
    {
        std::int64_t lastCheck = 0;
        std::int64_t lastNotice = 0;
        std::string latestVersion;
        std::uint64_t latestBuild = 0;
    };

    std::int64_t nowSeconds()
    {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    Cache readCache()
    {
        Cache cache;
        std::ifstream input(UserPaths::updateCache(), std::ios::binary);
        std::string line;
        try
        {
            while (std::getline(input, line))
            {
                const std::size_t separator = line.find('=');
                if (separator == std::string::npos) continue;
                const std::string key = line.substr(0, separator);
                const std::string value = line.substr(separator + 1);
                if (key == "lastCheck") cache.lastCheck = std::stoll(value);
                else if (key == "lastNotice") cache.lastNotice = std::stoll(value);
                else if (key == "latestVersion") cache.latestVersion = value;
                else if (key == "latestBuild") cache.latestBuild = std::stoull(value);
            }
        }
        catch (...)
        {
            return {};
        }
        return cache;
    }

    void writeCache(const Cache& cache)
    {
        const fs::path target = UserPaths::updateCache();
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        fs::path temporary = target;
        temporary += ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output) return;
            output << "lastCheck=" << cache.lastCheck << "\n"
                   << "lastNotice=" << cache.lastNotice << "\n"
                   << "latestVersion=" << cache.latestVersion << "\n"
                   << "latestBuild=" << cache.latestBuild << "\n";
        }
#ifdef _WIN32
        MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
        fs::rename(temporary, target, error);
#endif
    }

    bool disabled()
    {
        if (!ConfigManager::carregar().updateCheck) return true;
        const char* noUpdate = std::getenv("JLS_NO_UPDATE_CHECK");
        if (noUpdate && *noUpdate != '\0') return true;
        const char* ci = std::getenv("CI");
        return ci && *ci != '\0';
    }

    void spawnBackground()
    {
#ifdef _WIN32
        wchar_t executable[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return;
        std::wstring command = L"\"" + std::wstring(executable) + L"\" update --background";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &startup, &process))
        {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
#endif
    }
}

void UpdateNotifier::record(const Updater::AtualizacaoInfo& info)
{
    Cache cache = readCache();
    cache.lastCheck = nowSeconds();
    cache.latestVersion = info.disponivel ? info.versaoDisponivel : std::string{};
    cache.latestBuild = info.disponivel ? info.buildDisponivel : 0;
    if (!info.disponivel) cache.lastNotice = 0;
    writeCache(cache);
}

int UpdateNotifier::backgroundCheck()
{
    if (disabled()) return 0;
    const Updater::AtualizacaoInfo info = Updater::verificar();
    if (!info.erro.empty()) return 1;
    record(info);
    return 0;
}

void UpdateNotifier::afterCommand()
{
    if (disabled() || !ConsoleWin32::stdoutInterativo() || !ConsoleWin32::stderrInterativo()) return;

    Cache cache = readCache();
    const std::int64_t now = nowSeconds();
    const int versionComparison = Updater::compararVersoes(JLS_VERSION, cache.latestVersion);
    if (!cache.latestVersion.empty() && (versionComparison < 0 ||
        (versionComparison == 0 && cache.latestBuild > std::stoull(JLS_BUILD))) &&
        now - cache.lastNotice >= intervalSeconds)
    {
        std::cerr << "Atualizacao disponivel: JLScript " << cache.latestVersion;
        if (cache.latestBuild) std::cerr << " (build " << cache.latestBuild << ")";
        std::cerr << ". Execute 'jls update'.\n";
        cache.lastNotice = now;
        writeCache(cache);
    }
    if (now - cache.lastCheck >= intervalSeconds)
        spawnBackground();
}
