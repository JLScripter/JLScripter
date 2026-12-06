#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Module;
// Per Interpreter. Factories transfer ownership of the root Module.
class ModuleRegistry
{
public:
    using Factory = std::function<std::unique_ptr<Module>()>;
    ModuleRegistry();
    ~ModuleRegistry();
    ModuleRegistry(const ModuleRegistry &) = delete;
    ModuleRegistry &operator=(const ModuleRegistry &) = delete;
    void registrar(std::string name, std::vector<std::string> aliases, Factory factory, bool importable = true);
    bool possui(const std::string &name, bool importsOnly = false) const;
    std::string canonico(const std::string &name) const;
    Module *resolver(const std::string &name);
    void deprecar(const std::string &name, const std::string &replacement);
    std::string avisoDeprecacao(const std::string &name);
    bool aliasDeprecated(const std::string& name) const;
    std::vector<std::string> nomes(bool importsOnly = true) const;
    std::size_t instancias() const noexcept { return cache.size(); }

private:
    struct Definition
    {
        Factory factory;
        bool importable;
    };
    std::unordered_map<std::string, std::string> aliases;
    std::unordered_map<std::string, Definition> definitions;
    std::unordered_map<std::string, std::unique_ptr<Module>> cache;
    std::vector<std::string> creating;
    std::unordered_map<std::string, std::string> deprecated;
    std::unordered_set<std::string> warned;
};
