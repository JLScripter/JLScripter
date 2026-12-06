#pragma once

#include <string>
#include <vector>
#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/repl/terminal_settings.hpp"

struct JlsConfig
{
    jls::repl::TerminalSettings terminal;
    std::string tema = "dark";
    bool noColor = false;
    bool updateCheck = true;
    std::string aiName = "JLS_AI";
    std::string aiEndpoint = "";
    std::string aiModel = "";
    bool aiTypingEffect = true;
    std::string aiTypingSpeed = "normal";
    bool aiSpinner = true;
    bool aiEmoji = true;
    std::string aiLanguage = "auto";
    std::string aiDiagnostics = "both";
    bool aiAgentEnabled = true;
    bool aiNativeDiagnostics = true;
    bool aiDiagnosticsEnabled = true;
    bool aiDebug = false;
    bool aiWatch = false;
    bool aiWatchCode = true;
    bool aiWatchTerminal = true;
    bool aiWatchErrors = true;
    bool aiWatchTests = false;
    bool aiWatchFiles = true;
    bool aiNotifications = false;
    bool aiNotifyErrors = false;
    bool aiSuggestions = true;
    bool aiAutoExplain = true;
    bool aiAutoFix = false;
    bool aiVerbose = false;
};

class ConfigManager
{
public:
    static JlsConfig carregar();
    static bool salvar(const JlsConfig& config, const std::vector<std::string>& selectedKeys = {});
    static void aplicar(const JlsConfig& config);
};
