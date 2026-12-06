#include "std/style/style_effect_registry.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>

namespace
{
struct Registry
{
    std::mutex mutex;
    std::unordered_map<std::string, StyleEffectRegistry::Definition> definitions;
    std::unordered_map<std::string, std::string> aliases;

    Registry()
    {
        add({"fade", {"fade"}, {"ui"}, {"duracao", "delay", "repetir"}, {"ui"}});
        add({"digitar", {"digitar", "typing"}, {"terminal", "jlshell", "ui"},
             {"duracao", "delay", "repetir"}, {"terminal", "jlshell", "ui"}});
        add({"piscar", {"piscar", "blink"}, {"terminal", "jlshell", "ui"},
             {"duracao", "delay", "repetir"}, {"terminal", "jlshell", "ui"}});
    }

    void add(StyleEffectRegistry::Definition definition)
    {
        if (definition.name.empty() || definitions.count(definition.name))
            throw std::logic_error("StyleEffectRegistry: nome vazio ou duplicado.");
        const auto name = definition.name;
        for (const auto &alias : definition.aliases)
            if (alias.empty() || aliases.count(alias) || definitions.count(alias))
                throw std::logic_error("StyleEffectRegistry: alias vazio ou duplicado: " + alias);
        definitions.emplace(name, definition);
        aliases.emplace(name, name);
        for (const auto &alias : definition.aliases) aliases.emplace(alias, name);
    }
};

Registry &registry()
{
    static Registry value;
    return value;
}
}

void StyleEffectRegistry::registerEffect(Definition definition)
{
    auto &items = registry();
    std::lock_guard<std::mutex> lock(items.mutex);
    items.add(std::move(definition));
}

std::optional<StyleEffectRegistry::Definition> StyleEffectRegistry::resolve(const std::string &name)
{
    auto &items = registry();
    std::lock_guard<std::mutex> lock(items.mutex);
    const auto alias = items.aliases.find(name);
    if (alias == items.aliases.end()) return std::nullopt;
    const auto found = items.definitions.find(alias->second);
    return found == items.definitions.end() ? std::nullopt : std::optional<Definition>(found->second);
}

std::vector<StyleEffectRegistry::Definition> StyleEffectRegistry::all()
{
    auto &items = registry();
    std::lock_guard<std::mutex> lock(items.mutex);
    std::vector<Definition> result;
    result.reserve(items.definitions.size());
    for (const auto &item : items.definitions) result.push_back(item.second);
    std::sort(result.begin(), result.end(), [](const auto &left, const auto &right) { return left.name < right.name; });
    return result;
}
