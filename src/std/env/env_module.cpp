#include "std/env/env_module.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <cstdlib>
#include <fstream>
#include <string>

namespace
{
std::string aparar(const std::string &valor)
{
    const auto inicio = valor.find_first_not_of(" \t\r\n");
    if (inicio == std::string::npos) return "";
    const auto fim = valor.find_last_not_of(" \t\r\n");
    return valor.substr(inicio, fim - inicio + 1);
}

void definirAmbiente(const std::string &nome, const std::string &valor)
{
#ifdef _WIN32
    if (_putenv_s(nome.c_str(), valor.c_str()) != 0)
#else
    if (setenv(nome.c_str(), valor.c_str(), 1) != 0)
#endif
        throw std::runtime_error("#env.set falhou para '" + nome + "'.");
}

void removerAmbiente(const std::string &nome)
{
#ifdef _WIN32
    if (_putenv_s(nome.c_str(), "") != 0)
#else
    if (unsetenv(nome.c_str()) != 0)
#endif
        throw std::runtime_error("#env.remover falhou para '" + nome + "'.");
}
}

Module *EnvModule::criar()
{
    auto *env = new Module("env");
    env->definirNativo("get", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "env.get");
        const char *valor = std::getenv(ModuleUtils::texto(a, 0, "env.get").c_str());
        return valor ? Value::fromString(valor) : Value::null();
    });
    env->definirNativo("tem", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "env.tem");
        return Value::fromBoolean(std::getenv(ModuleUtils::texto(a, 0, "env.tem").c_str()) != nullptr);
    });
    env->definirNativo("set", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 2, "env.set");
        definirAmbiente(ModuleUtils::texto(a, 0, "env.set"), ModuleUtils::texto(a, 1, "env.set"));
        return Value::fromBoolean(true);
    });
    env->definirNativo("remover", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "env.remover");
        removerAmbiente(ModuleUtils::texto(a, 0, "env.remover"));
        return Value::fromBoolean(true);
    });
    env->definirNativo("carregar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "env.carregar");
        const std::string caminho = ModuleUtils::texto(a, 0, "env.carregar");
        std::ifstream entrada(caminho);
        if (!entrada) throw std::runtime_error("Arquivo nao encontrado: " + caminho + " (#env.carregar)");
        std::string linha;
        int carregadas = 0;
        while (std::getline(entrada, linha))
        {
            linha = aparar(linha);
            if (linha.empty() || linha.front() == '#') continue;
            const auto igual = linha.find('=');
            if (igual == std::string::npos || igual == 0)
                throw std::runtime_error("#env.carregar encontrou uma linha inválida no arquivo '" + caminho + "'.");
            std::string nome = aparar(linha.substr(0, igual));
            std::string valor = aparar(linha.substr(igual + 1));
            if (valor.size() >= 2 && ((valor.front() == '"' && valor.back() == '"') ||
                                      (valor.front() == '\'' && valor.back() == '\'')))
                valor = valor.substr(1, valor.size() - 2);
            definirAmbiente(nome, valor);
            ++carregadas;
        }
        return Value::fromNumber(carregadas);
    });
    env->definirAliasNativo("has", "tem");
    env->definirAliasNativo("obter", "get");
    env->definirAliasNativo("definir", "set");
    env->definirAliasNativo("remove", "remover");
    env->definirAliasNativo("load", "carregar");
    return env;
}
