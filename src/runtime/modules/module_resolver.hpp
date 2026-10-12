#pragma once

#include <string>
class ModuleRegistry;
class Module;

class ModuleResolver
{
public:
    explicit ModuleResolver(ModuleRegistry& registry);
    Module* carregar(const std::string &especificador);

private:
    ModuleRegistry& registry;
};
