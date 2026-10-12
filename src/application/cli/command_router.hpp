#pragma once

#include <functional>
#include <string>
#include <vector>

struct CliCommand
{
    std::string name;
    std::vector<std::string> aliases;
    std::string description;
    std::function<int(const std::vector<std::string>&)> handler;
};

class CommandRouter
{
public:
    void add(CliCommand command);
    bool contains(const std::string& name) const;
    int dispatch(const std::string& name, const std::vector<std::string>& arguments) const;
    std::string suggestion(const std::string& name) const;
    const std::vector<CliCommand>& commands() const noexcept;

private:
    std::vector<CliCommand> registered;
};
