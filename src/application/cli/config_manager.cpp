#include "application/cli/config_manager.hpp"
#include "application/cli/user_paths.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <map>
#include <stdexcept>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
    bool plainPath(const fs::path &path)
    {
        for (fs::path item = fs::absolute(path); !item.empty(); item = item.parent_path())
        {
            std::error_code error;
            if (fs::is_symlink(item, error)) return false;
#ifdef _WIN32
            const DWORD attributes = GetFileAttributesW(item.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
#endif
            if (item == item.root_path()) break;
        }
        return true;
    }

    class SettingsLock
    {
    public:
        explicit SettingsLock(const fs::path &path) : lock(fs::u8path(path.u8string() + ".lock"))
        {
#ifdef _WIN32
            handle = CreateFileW(lock.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            acquired = handle != INVALID_HANDLE_VALUE;
#else
            handle = open(lock.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
            acquired = handle >= 0;
#endif
        }
        ~SettingsLock()
        {
            if (!acquired) return;
#ifdef _WIN32
            CloseHandle(handle);
#else
            close(handle);
#endif
            std::error_code error;
            fs::remove(lock, error);
        }
        bool acquired = false;
        SettingsLock(const SettingsLock &) = delete;
        SettingsLock &operator=(const SettingsLock &) = delete;
    private:
        fs::path lock;
#ifdef _WIN32
        HANDLE handle = INVALID_HANDLE_VALUE;
#else
        int handle = -1;
#endif
    };

    bool lerBooleano(const std::string &valor, bool padrao)
    {
        if (valor == "1" || valor == "true" || valor == "on" || valor == "ligar")
            return true;
        if (valor == "0" || valor == "false" || valor == "off" || valor == "desligar")
            return false;
        return padrao;
    }

}

JlsConfig ConfigManager::carregar()
{
    JlsConfig cfg;
    const fs::path caminho = UserPaths::settings();
    if (!fs::exists(caminho))
        return cfg;

    std::ifstream arq(caminho);
    if (!arq)
        return cfg;

    std::string linha;
    while (std::getline(arq, linha))
    {
        const size_t pos = linha.find('=');
        if (pos == std::string::npos)
            continue;
        const std::string chave = linha.substr(0, pos);
        const std::string valor = linha.substr(pos + 1);

        if (chave == "tema")
            cfg.tema = valor;
        else if (chave == "noColor")
            cfg.noColor = (valor == "1" || valor == "true");
        else if (chave == "updateCheck")
            cfg.updateCheck = lerBooleano(valor, cfg.updateCheck);
        else if (chave == "aiName")
            cfg.aiName = valor;
        else if (chave == "aiEndpoint")
            cfg.aiEndpoint = valor;
        else if (chave == "aiModel")
            cfg.aiModel = valor;
        else if (chave == "aiTypingEffect")
            cfg.aiTypingEffect = lerBooleano(valor, cfg.aiTypingEffect);
        else if (chave == "aiTypingSpeed" && (valor == "fast" || valor == "normal" || valor == "slow"))
            cfg.aiTypingSpeed = valor;
        else if (chave == "aiSpinner")
            cfg.aiSpinner = lerBooleano(valor, cfg.aiSpinner);
        else if (chave == "aiEmoji")
            cfg.aiEmoji = lerBooleano(valor, cfg.aiEmoji);
        else if (chave == "aiProfile")
            cfg.aiProfile = valor;
        else if (chave == "aiLanguage")
            cfg.aiLanguage = valor;
        else if (chave == "aiDiagnostics")
            cfg.aiDiagnostics = valor;
        else if (chave == "aiAgentEnabled")
            cfg.aiAgentEnabled = lerBooleano(valor, cfg.aiAgentEnabled);
        else if (chave == "aiNativeDiagnostics")
            cfg.aiNativeDiagnostics = lerBooleano(valor, cfg.aiNativeDiagnostics);
        else if (chave == "aiDiagnosticsEnabled")
            cfg.aiDiagnosticsEnabled = lerBooleano(valor, cfg.aiDiagnosticsEnabled);
        else if (chave == "aiDebug")
            cfg.aiDebug = lerBooleano(valor, cfg.aiDebug);
        else if (chave == "aiWatch")
            cfg.aiWatch = lerBooleano(valor, cfg.aiWatch);
        else if (chave == "aiWatchCode")
            cfg.aiWatchCode = lerBooleano(valor, cfg.aiWatchCode);
        else if (chave == "aiWatchTerminal")
            cfg.aiWatchTerminal = lerBooleano(valor, cfg.aiWatchTerminal);
        else if (chave == "aiWatchErrors")
            cfg.aiWatchErrors = lerBooleano(valor, cfg.aiWatchErrors);
        else if (chave == "aiWatchTests")
            cfg.aiWatchTests = lerBooleano(valor, cfg.aiWatchTests);
        else if (chave == "aiWatchFiles")
            cfg.aiWatchFiles = lerBooleano(valor, cfg.aiWatchFiles);
        else if (chave == "aiNotifications")
            cfg.aiNotifications = lerBooleano(valor, cfg.aiNotifications);
        else if (chave == "aiNotifyErrors")
            cfg.aiNotifyErrors = lerBooleano(valor, cfg.aiNotifyErrors);
        else if (chave == "aiSuggestions")
            cfg.aiSuggestions = lerBooleano(valor, cfg.aiSuggestions);
        else if (chave == "aiAutoExplain")
            cfg.aiAutoExplain = lerBooleano(valor, cfg.aiAutoExplain);
        else if (chave == "aiAutoFix")
            cfg.aiAutoFix = lerBooleano(valor, cfg.aiAutoFix);
        else if (chave == "aiContextMemory")
            cfg.aiContextMemory = lerBooleano(valor, cfg.aiContextMemory);
        else if (chave == "aiEntityMemory")
            cfg.aiEntityMemory = lerBooleano(valor, cfg.aiEntityMemory);
        else if (chave == "aiAvoidRepetition")
            cfg.aiAvoidRepetition = lerBooleano(valor, cfg.aiAvoidRepetition);
        else if (chave == "aiAcknowledge")
            cfg.aiAcknowledge = lerBooleano(valor, cfg.aiAcknowledge);
        else if (chave == "aiFollowUp")
            cfg.aiFollowUp = lerBooleano(valor, cfg.aiFollowUp);
        else if (chave == "aiRuleInspector")
            cfg.aiRuleInspector = lerBooleano(valor, cfg.aiRuleInspector);
        else if (chave == "aiVerbose")
            cfg.aiVerbose = lerBooleano(valor, cfg.aiVerbose);
    }
    return cfg;
}

bool ConfigManager::salvar(const JlsConfig &config, const std::vector<std::string> &selectedKeys)
{
    // Build known values first, then merge under the shared Python/C++ lock.
    std::ostringstream arq;
    arq << "tema=" << config.tema << "\n"
        << "noColor=" << (config.noColor ? "1" : "0") << "\n"
        << "updateCheck=" << (config.updateCheck ? "1" : "0") << "\n"
        << "aiName=" << config.aiName << "\n"
        << "aiEndpoint=" << config.aiEndpoint << "\n"
        << "aiModel=" << config.aiModel << "\n"
        << "aiTypingEffect=" << (config.aiTypingEffect ? "1" : "0") << "\n"
        << "aiTypingSpeed=" << config.aiTypingSpeed << "\n"
        << "aiSpinner=" << (config.aiSpinner ? "1" : "0") << "\n"
        << "aiEmoji=" << (config.aiEmoji ? "1" : "0") << "\n"
        << "aiProfile=" << config.aiProfile << "\n"
        << "aiLanguage=" << config.aiLanguage << "\n"
        << "aiDiagnostics=" << config.aiDiagnostics << "\n"
        << "aiAgentEnabled=" << (config.aiAgentEnabled ? "1" : "0") << "\n"
        << "aiNativeDiagnostics=" << (config.aiNativeDiagnostics ? "1" : "0") << "\n"
        << "aiDiagnosticsEnabled=" << (config.aiDiagnosticsEnabled ? "1" : "0") << "\n"
        << "aiDebug=" << (config.aiDebug ? "1" : "0") << "\n"
        << "aiWatch=" << (config.aiWatch ? "1" : "0") << "\n"
        << "aiWatchCode=" << (config.aiWatchCode ? "1" : "0") << "\n"
        << "aiWatchTerminal=" << (config.aiWatchTerminal ? "1" : "0") << "\n"
        << "aiWatchErrors=" << (config.aiWatchErrors ? "1" : "0") << "\n"
        << "aiWatchTests=" << (config.aiWatchTests ? "1" : "0") << "\n"
        << "aiWatchFiles=" << (config.aiWatchFiles ? "1" : "0") << "\n"
        << "aiNotifications=" << (config.aiNotifications ? "1" : "0") << "\n"
        << "aiNotifyErrors=" << (config.aiNotifyErrors ? "1" : "0") << "\n"
        << "aiSuggestions=" << (config.aiSuggestions ? "1" : "0") << "\n"
        << "aiAutoExplain=" << (config.aiAutoExplain ? "1" : "0") << "\n"
        << "aiAutoFix=" << (config.aiAutoFix ? "1" : "0") << "\n"
        << "aiContextMemory=" << (config.aiContextMemory ? "1" : "0") << "\n"
        << "aiEntityMemory=" << (config.aiEntityMemory ? "1" : "0") << "\n"
        << "aiAvoidRepetition=" << (config.aiAvoidRepetition ? "1" : "0") << "\n"
        << "aiAcknowledge=" << (config.aiAcknowledge ? "1" : "0") << "\n"
        << "aiFollowUp=" << (config.aiFollowUp ? "1" : "0") << "\n"
        << "aiRuleInspector=" << (config.aiRuleInspector ? "1" : "0") << "\n"
        << "aiVerbose=" << (config.aiVerbose ? "1" : "0") << "\n";

    try
    {
        const fs::path caminho = fs::absolute(UserPaths::settings());
        if (!plainPath(caminho)) return false;
        fs::create_directories(caminho.parent_path());
        SettingsLock lock(caminho);
        if (!lock.acquired) return false;
        std::map<std::string, std::string> values;
        auto readValues = [&](std::istream &input, bool onlySelected = false)
        {
            std::string line;
            while (std::getline(input, line))
            {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                const auto separator = line.find('=');
                if (separator != std::string::npos && separator > 0 && line[0] != '#')
                {
                    const std::string key = line.substr(0, separator);
                    if (!onlySelected || selectedKeys.empty() || std::find(selectedKeys.begin(), selectedKeys.end(), key) != selectedKeys.end())
                        values[key] = line.substr(separator + 1);
                }
            }
        };
        if (fs::exists(caminho))
        {
            if (fs::file_size(caminho) > 256 * 1024) return false;
            std::ifstream existing(caminho, std::ios::binary);
            if (!existing) return false;
            readValues(existing);
        }
        const std::string serialized = arq.str();
        // Values are line-based: reject injection rather than silently changing other options.
        for (const auto *value : {&config.tema, &config.aiName, &config.aiEndpoint, &config.aiModel,
                                  &config.aiTypingSpeed, &config.aiProfile, &config.aiLanguage, &config.aiDiagnostics})
            if (value->find_first_of("\r\n") != std::string::npos || value->find('\0') != std::string::npos) return false;
        std::istringstream known(serialized);
        readValues(known, true);
        const fs::path temporary = fs::u8path(caminho.u8string() + "." +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        for (const auto &entry : values) output << entry.first << "=" << entry.second << "\n";
        output.flush();
        const bool written = output.good();
        output.close();
        bool replaced = false;
        if (written)
        {
#ifdef _WIN32
            replaced = MoveFileExW(temporary.c_str(), caminho.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
            std::error_code error;
            fs::rename(temporary, caminho, error);
            replaced = !error;
#endif
        }
        std::error_code cleanup;
        fs::remove(temporary, cleanup);
        return replaced;
    }
    catch (const std::exception &)
    {
        return false;
    }
}

void ConfigManager::aplicar(const JlsConfig &config)
{
    if (config.tema == "light")
        ThemeManager::setTema(ThemeStyle::Light);
    else if (config.tema == "mono")
        ThemeManager::setTema(ThemeStyle::Mono);
    else
        ThemeManager::setTema(ThemeStyle::Dark);

    if (config.noColor)
        ThemeManager::setNoColor(true);
}
