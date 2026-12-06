#include "std/cli/cli_module.hpp"

#include "runtime/core/module.hpp"
#include "std/cli/cli_app.hpp"
#include "std/cli/cli_terminal.hpp"
#include "std/cli/cli_testing.hpp"
#include "std/common/module_utils.hpp"

#include <memory>
#include <mutex>

namespace {
std::mutex argumentosMutex;
std::vector<std::string> argumentosAtuais;
} // namespace

void CliModule::definirArgumentos(const std::vector<std::string> &argumentos) {
  std::lock_guard<std::mutex> trava(argumentosMutex);
  argumentosAtuais = argumentos;
}

std::vector<std::string> CliModule::argumentos() {
  std::lock_guard<std::mutex> trava(argumentosMutex);
  return argumentosAtuais;
}

Module *CliModule::criar(CallbackFactory criarCallback) {
  auto *modulo = new Module("cli");
  modulo->definirNativo("criar", [criarCallback](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "cli.criar");
    if (a[0].tipo == ValueType::OBJECT)
      return Value::fromNative(std::make_shared<CliApp>(a[0], criarCallback));
    return Value::fromNative(std::make_shared<CliApp>(
        ModuleUtils::texto(a, 0, "cli.criar"), criarCallback));
  });
  modulo->definirAliasNativo("create", "criar");
  modulo->definirNativo("testar", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 2, 2, "cli.testar");
    auto app = std::dynamic_pointer_cast<CliApp>(args[0].nativo);
    if (!app)
      throw cliArgumentError("cli.testar exige uma aplicacao cli.criar.");
    return CliTesting::run(*app, args[1]);
  });
  modulo->definirAliasNativo("test", "testar");
  CliTerminal::registerMethods(*modulo);
  return modulo;
}
