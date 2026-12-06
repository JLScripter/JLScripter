#include "runtime/modules/module_registry.hpp"
#include "runtime/core/module.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <unordered_set>
#include <utility>

ModuleRegistry::ModuleRegistry() = default;
ModuleRegistry::~ModuleRegistry() = default;

void ModuleRegistry::registrar(std::string name, std::vector<std::string> otherNames, Factory factory, bool importable)
{
    if (!factory)
        throw std::logic_error("ModuleRegistry exige factory real.");
    otherNames.insert(otherNames.begin(), name);
    std::unordered_set<std::string> unique;
    for (const auto &entry : otherNames)
        if (entry.empty() || entry.front() == '#' || !unique.insert(entry).second || aliases.count(entry))
            throw std::logic_error("Modulo/alias duplicado ou invalido: " + entry);
    definitions.emplace(name, Definition{std::move(factory), importable});
    for (const auto &entry : otherNames)
        aliases.emplace(entry, name);
}

bool ModuleRegistry::possui(const std::string &name, bool importsOnly) const
{
    const auto found = aliases.find(name);
    return found != aliases.end() && (!importsOnly || definitions.at(found->second).importable);
}

void ModuleRegistry::deprecar(const std::string& name,const std::string& replacement)
{
    if(!possui(name,true)||!possui(replacement,true)||canonico(name)!=canonico(replacement))
        throw std::logic_error("Alias deprecated deve resolver para a mesma implementacao.");
    deprecated[name]=replacement;
}
std::string ModuleRegistry::avisoDeprecacao(const std::string& name)
{
    const auto found=deprecated.find(name);
    if(found==deprecated.end() || !warned.insert(name).second)return {};
    return "DeprecatedModuleWarning: #"+name+" foi renomeado para #"+found->second+". Use import #"+found->second+".";
}

std::string ModuleRegistry::canonico(const std::string &name) const
{
    const auto found = aliases.find(name);
    if (found == aliases.end())
        throw JLRuntimeError(JLErrorCode::MODULE_NOT_FOUND,
                             "Modulo oficial inexistente: #" + name, "import", "module", "registered module", "STRING", name);
    return found->second;
}

Module *ModuleRegistry::resolver(const std::string &name)
{
    const auto canonical = canonico(name);
    const auto existing = cache.find(canonical);
    if (existing != cache.end())
        return existing->second.get();
    if (std::find(creating.begin(), creating.end(), canonical) != creating.end())
        throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Ciclo entre factories de modulos: " + canonical, "import", "module");
    creating.push_back(canonical);
    try
    {
        auto instance = definitions.at(canonical).factory();
        if (!instance)
            throw JLRuntimeError(JLErrorCode::INTERNAL, "Factory retornou modulo nulo: " + canonical, "import", "module");
        auto *result = instance.get();
        cache.emplace(canonical, std::move(instance));
        creating.pop_back();
        return result;
    }
    catch (...)
    {
        creating.pop_back();
        throw;
    }
}

bool ModuleRegistry::aliasDeprecated(const std::string& name) const {return deprecated.count(name)!=0;}

std::vector<std::string> ModuleRegistry::nomes(bool importsOnly) const
{
    std::vector<std::string> result;
    for (const auto &entry : aliases)
        if (!importsOnly || definitions.at(entry.second).importable)
            result.push_back(entry.first);
    std::sort(result.begin(), result.end());
    return result;
}
