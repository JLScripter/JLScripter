#include "application/cli/repl/terminal_settings.hpp"
#include <algorithm>
#include <functional>
#include <stdexcept>

namespace jls::repl
{
    namespace
    {
        struct Setting
        {
            std::string name;
            std::function<std::string(const TerminalSettings &)> get;
            std::function<bool(TerminalSettings &, const std::string &)> set;
        };
        const std::vector<Setting> &schema()
        {
            static const std::vector<Setting> definitions = []
            {
                std::vector<Setting> values;
                const auto boolean = [&](const std::string &name, bool TerminalSettings::*member)
                {
                    values.push_back({"terminal." + name, [member](const auto &settings)
                                      { return settings.*member ? "true" : "false"; },
                                      [member](auto &settings, const auto &text)
                                      {if(text!="true" && text!="false" && text!="1" && text!="0" && text!="on" && text!="off")return false;settings.*member=text=="true" || text=="1" || text=="on";return true; }});
                };
                boolean("inlineSuggestions", &TerminalSettings::inlineSuggestions);
                boolean("syntaxHighlight", &TerminalSettings::syntaxHighlight);
                boolean("history", &TerminalSettings::history);
                boolean("gitContext", &TerminalSettings::gitContext);
                boolean("companion", &TerminalSettings::companion);
                boolean("externalCommands", &TerminalSettings::externalCommands);
                boolean("vscodeBridge", &TerminalSettings::vscodeBridge);
                boolean("scrollFollowInput", &TerminalSettings::scrollFollowInput);
                boolean("bracketMatching", &TerminalSettings::bracketMatching);
                boolean("completionMenu", &TerminalSettings::completionMenu);
                boolean("multilineNumbers", &TerminalSettings::multilineNumbers);
                boolean("acceptSuggestionRight", &TerminalSettings::acceptSuggestionRight);
                boolean("effects.enabled", &TerminalSettings::effectsEnabled);
                boolean("effects.spinner", &TerminalSettings::spinner);
                boolean("effects.typing", &TerminalSettings::typing);
                const auto choice = [&](const std::string &name, std::string TerminalSettings::*member, std::vector<std::string> allowed)
                {
                    values.push_back({"terminal." + name, [member](const auto &settings)
                                      { return settings.*member; },
                                      [member, allowed](auto &settings, const auto &text)
                                      {if(std::find(allowed.begin(),allowed.end(),text)==allowed.end())return false;settings.*member=text;return true; }});
                };
                choice("theme", &TerminalSettings::theme, {"inherit", "dark", "light", "mono", "jls"});
                choice("effects.speed", &TerminalSettings::effectsSpeed, {"off", "fast", "normal", "relaxed"});
                choice("promptStyle", &TerminalSettings::promptStyle, {"minimal", "default", "context"});
                choice("companionLevel", &TerminalSettings::companionLevel, {"quiet", "normal", "helpful"});
                values.push_back({"terminal.historyLimit", [](const auto &settings)
                                  { return std::to_string(settings.historyLimit); },
                                  [](auto &settings, const std::string &text)
                                  {
                                      if (text.empty() || text.size() > 5 || !std::all_of(text.begin(), text.end(), [](char ch)
                                                                                          { return ch >= '0' && ch <= '9'; }))
                                          return false;
                                      const auto limit = std::stoul(text);
                                      if (limit < 1 || limit > 10000)
                                          return false;
                                      settings.historyLimit = static_cast<unsigned int>(limit);
                                      return true;
                                  }});
                return values;
            }();
            return definitions;
        }
    }
    std::vector<std::string> TerminalSettingsSchema::keys()
    {
        std::vector<std::string> result;
        for (const auto &entry : schema())
            result.push_back(entry.name);
        return result;
    }
    std::string TerminalSettingsSchema::get(const TerminalSettings &settings, const std::string &key)
    {
        for (const auto &entry : schema())
            if (entry.name == key)
                return entry.get(settings);
        throw std::invalid_argument("Configuracao desconhecida: " + key);
    }
    bool TerminalSettingsSchema::set(TerminalSettings &settings, const std::string &key, const std::string &value, std::string *error)
    {
        for (const auto &entry : schema())
            if (entry.name == key)
            {
                if (entry.set(settings, value))
                    return true;
                if (error)
                    *error = "Valor invalido para " + key;
                return false;
            }
        if (error)
            *error = "Configuracao desconhecida: " + key;
        return false;
    }
}
