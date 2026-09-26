#include "config_manager.hpp"
#include "user_paths.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace
{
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

bool ConfigManager::salvar(const JlsConfig &config)
{
    const fs::path caminho = UserPaths::settings();
    std::error_code ec;
    fs::create_directories(caminho.parent_path(), ec);

    std::ofstream arq(caminho, std::ios::binary);
    if (!arq)
        return false;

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

    return true;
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
