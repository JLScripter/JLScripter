#pragma once

#include <functional>
#include <string>
#include <vector>
#include <iosfwd>

std::vector<std::string> commandWords(const std::string& line);

struct CliCommand
{
    std::string name;
    std::vector<std::string> aliases;
    std::string description;
    std::function<int(const std::vector<std::string>&)> handler;
    std::string category = "CLI";
    std::string usage = "";
    bool interactiveAllowed = true;
    std::vector<std::string> arguments = {};
    std::vector<std::string> options = {};
    std::vector<std::string> examples = {};
    std::string origin = "CLI";
    std::string status = "stable";
    bool experimental = false;
    bool deprecated = false;
};

class CommandRouter
{
public:
    void add(CliCommand command);
    bool contains(const std::string& name) const;
    int dispatch(const std::string& name, const std::vector<std::string>& arguments) const;
    std::string suggestion(const std::string& name) const;
    const std::vector<CliCommand>& commands() const noexcept;
    const CliCommand* find(const std::string& name) const;
    void describe(const std::string& name, const std::string& category, const std::string& usage,
                  std::vector<std::string> options = {}, std::vector<std::string> arguments = {},
                  std::vector<std::string> examples = {});
    bool writeHelp(std::ostream& output, const std::string& query = "", const std::string& prefix = "") const;

private:
    std::vector<CliCommand> registered;
};
