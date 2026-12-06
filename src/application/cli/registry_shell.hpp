#pragma once

#include <string>
#include <vector>

// JLShell command adapter; the Registry owns its menus and HTTP contract.
class RegistryShell
{
public:
    static bool reconhece(const std::string& linha);
    static int executar(const std::vector<std::string>& argumentos);
};
