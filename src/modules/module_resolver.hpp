#pragma once

#include <string>
#include <unordered_set>

class ModuleResolver
{
public:
    ModuleResolver();
    void carregar(const std::string &especificador);

private:
    std::unordered_set<std::string> modulosNativos;
    std::unordered_set<std::string> carregados;
};
