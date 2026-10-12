#include "application/cli/argument_parser.hpp"

#include <algorithm>

bool ParsedCommandArguments::has(const std::string &name) const
{
    return flags.count(name) != 0 || values.count(name) != 0;
}

std::string ParsedCommandArguments::value(const std::string &name) const
{
    const auto found = values.find(name);
    return found == values.end() ? std::string{} : found->second;
}

ParsedCommandArguments ArgumentParser::parse(
    const std::vector<std::string> &arguments,
    const std::vector<CliOptionDefinition> &options,
    bool separateProgramArguments)
{
    ParsedCommandArguments result;
    bool afterSeparator = false;

    const auto byLong = [&options](const std::string &name)
    {
        return std::find_if(options.begin(), options.end(), [&](const CliOptionDefinition &option)
                            { return option.longName == name; });
    };
    const auto byShort = [&options](char name)
    {
        return std::find_if(options.begin(), options.end(), [&](const CliOptionDefinition &option)
                            { return option.shortName == name && name != '\0'; });
    };

    for (std::size_t index = 0; index < arguments.size(); ++index)
    {
        const std::string &argument = arguments[index];
        if (afterSeparator)
        {
            (separateProgramArguments ? result.programArguments : result.positionals).push_back(argument);
            continue;
        }
        if (argument == "--")
        {
            afterSeparator = true;
            continue;
        }

        std::string name;
        std::string inlineValue;
        bool hasInlineValue = false;
        std::vector<CliOptionDefinition>::const_iterator definition = options.end();
        if (argument.rfind("--", 0) == 0 && argument.size() > 2)
        {
            name = argument.substr(2);
            const std::size_t equals = name.find('=');
            if (equals != std::string::npos)
            {
                inlineValue = name.substr(equals + 1);
                name.resize(equals);
                hasInlineValue = true;
            }
            definition = byLong(name);
        }
        else if (argument.size() == 2 && argument[0] == '-')
        {
            definition = byShort(argument[1]);
            if (definition != options.end())
                name = definition->longName;
        }
        else
        {
            result.positionals.push_back(argument);
            continue;
        }

        if (definition == options.end())
        {
            result.valid = false;
            result.error = "Opcao desconhecida: " + argument;
            return result;
        }
        if (!definition->requiresValue)
        {
            if (hasInlineValue)
            {
                result.valid = false;
                result.error = "A opcao --" + name + " nao aceita valor.";
                return result;
            }
            result.flags.insert(name);
            continue;
        }

        std::string optionValue = inlineValue;
        if (!hasInlineValue)
        {
            if (++index >= arguments.size() || arguments[index] == "--")
            {
                result.valid = false;
                result.error = "A opcao --" + name + " exige um valor.";
                return result;
            }
            optionValue = arguments[index];
        }
        if (optionValue.empty())
        {
            result.valid = false;
            result.error = "A opcao --" + name + " exige um valor nao vazio.";
            return result;
        }
        result.values[name] = optionValue;
    }
    return result;
}
