#pragma once
#include <string>
#include <vector>

namespace jls::repl
{
    struct TerminalSettings
    {
        std::string theme = "inherit", promptStyle = "default", companionLevel = "normal";
        bool inlineSuggestions = true, syntaxHighlight = true, history = true, gitContext = true;
        bool companion = true, externalCommands = true, vscodeBridge = true, scrollFollowInput = true;
        bool bracketMatching = true, completionMenu = true, multilineNumbers = false, acceptSuggestionRight = false;
        unsigned int historyLimit = 1000;
        bool effectsEnabled = true, spinner = true, typing = false;
        std::string effectsSpeed = "normal";
    };
    class TerminalSettingsSchema
    {
    public:
        static std::vector<std::string> keys();
        static std::string get(const TerminalSettings &settings, const std::string &key);
        static bool set(TerminalSettings &settings, const std::string &key, const std::string &value, std::string *error = nullptr);
    };
}
