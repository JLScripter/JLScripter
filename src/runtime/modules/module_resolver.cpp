#include "runtime/modules/module_resolver.hpp"

#include "runtime/modules/module_registry.hpp"
#include "diagnostics/runtime_error.hpp"

ModuleResolver::ModuleResolver(ModuleRegistry& registry) : registry(registry) {}

Module* ModuleResolver::carregar(const std::string &especificador)
{
    if (!especificador.empty() && especificador.front() == '#')
    {
        const std::string nome = especificador.substr(1);
        if (!registry.possui(nome, true))
            throw JLRuntimeError(JLErrorCode::MODULE_NOT_FOUND, "Modulo oficial inexistente: " + especificador,
                "import", "module", "registered module", "STRING", especificador);
        return registry.resolver(nome);
    }
    else
    {
        // Se o usuario tentou "import math" sem "#", o nome pode ser um
        // modulo oficial: sugere a forma correta em vez de falhar como
        // "biblioteca externa".
        if (registry.possui(especificador, true))
            throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Use 'import #" + especificador + "' para o modulo oficial '" + especificador + "'.", "import", "module");
        throw JLRuntimeError(JLErrorCode::MODULE_NOT_FOUND, "Biblioteca externa nao instalada: " + especificador, "import", "module");
    }

}
