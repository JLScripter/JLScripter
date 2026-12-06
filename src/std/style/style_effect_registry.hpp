#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// Extensible registry for future presentation TEGs/effects. Metadata is
// validated centrally; individual renderers decide whether they can execute it.
class StyleEffectRegistry final
{
public:
    struct Definition
    {
        std::string name;
        std::vector<std::string> aliases;
        std::vector<std::string> contexts;
        std::vector<std::string> arguments;
        std::vector<std::string> renderers;
    };

    static void registerEffect(Definition definition);
    static std::optional<Definition> resolve(const std::string &name);
    static std::vector<Definition> all();
};
