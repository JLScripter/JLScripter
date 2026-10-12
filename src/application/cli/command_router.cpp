#include "application/cli/command_router.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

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
