#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct CliOptionDefinition
{
    std::string longName;
    char shortName = '\0';
    bool requiresValue = false;
};

struct ParsedCommandArguments
{
    bool valid = true;
    std::string error;
    std::vector<std::string> positionals;
    std::vector<std::string> programArguments;
    std::unordered_set<std::string> flags;
    std::unordered_map<std::string, std::string> values;

    bool has(const std::string& name) const;
    std::string value(const std::string& name) const;
};

class ArgumentParser
{
public:
    static ParsedCommandArguments parse(
        const std::vector<std::string>& arguments,
        const std::vector<CliOptionDefinition>& options,
        bool separateProgramArguments = false);
};
