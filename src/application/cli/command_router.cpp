#include "application/cli/command_router.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>
#include <ostream>

namespace
{
    std::size_t editDistance(const std::string &left, const std::string &right)
    {
        std::vector<std::size_t> previous(right.size() + 1), current(right.size() + 1);
        for (std::size_t index = 0; index <= right.size(); ++index)
            previous[index] = index;
        for (std::size_t row = 1; row <= left.size(); ++row)
        {
            current[0] = row;
            for (std::size_t column = 1; column <= right.size(); ++column)
            {
                const std::size_t cost = left[row - 1] == right[column - 1] ? 0 : 1;
                current[column] = std::min({current[column - 1] + 1, previous[column] + 1,
                                            previous[column - 1] + cost});
            }
            previous.swap(current);
        }
        return previous.back();
    }
}

void CommandRouter::add(CliCommand command)
{
    if (contains(command.name))
        throw std::logic_error("Comando CLI duplicado: " + command.name);
    for (const auto& alias : command.aliases)
        if (alias == command.name || contains(alias) ||
            std::count(command.aliases.begin(), command.aliases.end(), alias) != 1)
            throw std::logic_error("Alias CLI duplicado: " + alias);
    if (command.usage.empty()) command.usage = command.name;
    registered.push_back(std::move(command));
}

bool CommandRouter::contains(const std::string &name) const
{
    return std::any_of(registered.begin(), registered.end(), [&](const CliCommand &command)
                       { return command.name == name ||
                                std::find(command.aliases.begin(), command.aliases.end(), name) != command.aliases.end(); });
}

int CommandRouter::dispatch(const std::string &name, const std::vector<std::string> &arguments) const
{
    const auto found = std::find_if(registered.begin(), registered.end(), [&](const CliCommand &command)
                                    { return command.name == name ||
                                             std::find(command.aliases.begin(), command.aliases.end(), name) != command.aliases.end(); });
    if (found == registered.end())
        throw std::invalid_argument("Comando CLI nao registrado: " + name);
    return found->handler(arguments);
}

std::string CommandRouter::suggestion(const std::string &name) const
{
    std::string best;
    std::size_t bestDistance = std::numeric_limits<std::size_t>::max();
    for (const CliCommand &command : registered)
    {
        const std::size_t distance = editDistance(name, command.name);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = command.name;
        }
    }
    return bestDistance <= 2 ? best : std::string{};
}

const std::vector<CliCommand> &CommandRouter::commands() const noexcept
{
    return registered;
}

const CliCommand* CommandRouter::find(const std::string& name) const
{
    for (const auto& command : registered)
        if (command.name == name || std::find(command.aliases.begin(), command.aliases.end(), name) != command.aliases.end())
            return &command;
    return nullptr;
}

void CommandRouter::describe(const std::string& name, const std::string& category, const std::string& usage,
                             std::vector<std::string> options, std::vector<std::string> arguments,
                             std::vector<std::string> examples)
{
    for (auto& command : registered) if (command.name == name) {
        command.category = category;
        command.usage = usage;
        command.options = std::move(options);
        command.arguments = std::move(arguments);
        command.examples = std::move(examples);
        return;
    }
    throw std::logic_error("Metadata sem handler registrado: " + name);
}

bool CommandRouter::writeHelp(std::ostream& output, const std::string& query, const std::string& prefix) const
{
    if (const auto* command = find(query)) {
        output << prefix << command->usage << '\n' << command->description << '\n'
               << "Categoria: " << command->category << " | Origem: " << command->origin
               << " | Estado: " << command->status << '\n';
        if (!command->aliases.empty()) {
            output << "Aliases:";
            for (const auto& alias : command->aliases) output << ' ' << alias;
            output << '\n';
        }
        for (const auto& argument : command->arguments) output << "  Argumento: " << argument << '\n';
        for (const auto& option : command->options) output << "  " << option << '\n';
        for (const auto& example : command->examples) output << "  Exemplo: " << prefix << example << '\n';
        return true;
    }
    std::vector<std::string> categories;
    for (const auto& command : registered)
        if ((query.empty() || command.category == query) &&
            std::find(categories.begin(), categories.end(), command.category) == categories.end())
            categories.push_back(command.category);
    for (const auto& category : categories) {
        output << '\n' << category << '\n';
        for (const auto& command : registered) if (command.category == category)
            output << "  " << prefix << command.usage << "\n    " << command.description << '\n';
    }
    return !categories.empty();
}

std::vector < std::string > commandWords(const std::string & line) {
    std::vector < std::string > words;
    std::string current;
    char quote = 0;
    bool started = false;
    for (char c: line) {
        if (quote) {
            if (c == quote)
            quote = 0;
            else
            current += c;
            started = true;
        }
        else if (c == '"' || c == '\'') {
            quote = c;
            started = true;
        }
        else if (std::isspace(static_cast < unsigned char >(c))) {
            if (started) {
                words.push_back(current);
                current.clear();
                started = false;
            }
        }
        else {
            current += c;
            started = true;
        }
    }
    if (quote)
    throw std::runtime_error("ArgumentError: aspas nao finalizadas no comando.");
    if (started)
    words.push_back(current);
    return words;
}
