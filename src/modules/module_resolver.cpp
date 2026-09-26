#include "module_resolver.hpp"

#include <stdexcept>

ModuleResolver::ModuleResolver()
    : modulosNativos({"api", "math", "watch", "whatsapp", "json", "system", "connector", "mobile",
                      "file", "env", "log", "csv", "database", "crypto", "compress", "xml", "process", "net", "thread", "test", "cli", "email", "image", "audio", "style", "ui", "compiler", "compilador"})
{
    // Lista de modulos oficiais REALMENTE implementados. Qualquer outro
    // nome com "#" e rejeitado com erro claro ("biblioteca nao encontrada"),
    // em vez de ser aceito silenciosamente como no passado.
}

void ModuleResolver::carregar(const std::string &especificador)
{
    if (carregados.find(especificador) != carregados.end())
        return;

    if (!especificador.empty() && especificador.front() == '#')
    {
        const std::string nome = especificador.substr(1);
        if (modulosNativos.find(nome) == modulosNativos.end())
            throw std::runtime_error("Modulo oficial inexistente: " + especificador);
    }
    else
    {
        // Se o usuario tentou "import math" sem "#", o nome pode ser um
        // modulo oficial: sugere a forma correta em vez de falhar como
        // "biblioteca externa".
        if (modulosNativos.find(especificador) != modulosNativos.end())
            throw std::runtime_error("Use 'import #" + especificador + "' para o modulo oficial '" + especificador + "'.");
        throw std::runtime_error("Biblioteca externa nao instalada: " + especificador);
    }

    carregados.insert(especificador);
}
