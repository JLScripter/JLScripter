#include "std/cli/cli_module.hpp"

#include "std/cli/cli_app.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <memory>
#include <mutex>

namespace
{
std::mutex argumentosMutex;
std::vector<std::string> argumentosAtuais;
}

void CliModule::definirArgumentos(const std::vector<std::string> &argumentos)
{
    std::lock_guard<std::mutex> trava(argumentosMutex);
    argumentosAtuais = argumentos;
}

std::vector<std::string> CliModule::argumentos()
{
    std::lock_guard<std::mutex> trava(argumentosMutex);
    return argumentosAtuais;
}

Module *CliModule::criar(CallbackFactory criarCallback)
{
    auto *modulo = new Module("cli");
    modulo->definirNativo("criar", [criarCallback](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "cli.criar");
        return Value::fromNative(std::make_shared<CliApp>(ModuleUtils::texto(a, 0, "cli.criar"), criarCallback));
    });
    modulo->definirAliasNativo("create", "criar");
    return modulo;
}
