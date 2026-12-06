#include "std/cli/cli_context.hpp"
#include "application/cli/console_win32.hpp"
#include "runtime/core/object.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/cli/cli_module.hpp"
#include "std/common/module_utils.hpp"
#include <cmath>
#include <filesystem>
#include <iostream>

CliContext::CliContext(Value data, std::shared_ptr<CliSessionState> state,
                       jls::cancellation::Signal value)
    : NativeObject("cli.context"), data(std::move(data)),
      session(std::move(state)), signal(std::move(value)) {}
bool CliContext::possuiPropriedade(const std::string &name) const {
  return name == "cwd" || name == "diretorio" || name == "cancelado" ||
         name == "cancelled" || name == "codigo" || name == "exitCode" ||
         data.objeto->existe(name);
}
Value CliContext::obterPropriedade(const std::string &name) const {
  if (name == "cwd" || name == "diretorio")
    return Value::fromString(std::filesystem::current_path().u8string());
  if (name == "cancelado" || name == "cancelled")
    return Value::fromBoolean(signal->load() ||
                              jls::cancellation::requested() ||
                              TimeRuntime::paradaFoiSolicitada());
  if (name == "codigo" || name == "exitCode")
    return Value::fromNumber(code);
  return data.objeto->obter(name);
}
bool CliContext::possuiMetodo(const std::string &name) const {
  return name == "numero" || name == "number" || name == "texto" ||
         name == "text" || name == "flag" || name == "ler" || name == "read" ||
         name == "escrever" || name == "write" || name == "erro" ||
         name == "error" || name == "sair" || name == "exit" ||
         name == "cancelar" || name == "cancel" || name == "codigoSaida" ||
         name == "setExitCode";
}
Value CliContext::executarMetodo(const std::string &name,
                                 const std::vector<Value> &args) {
  if (name == "cancelar" || name == "cancel") {
    ModuleUtils::quantidade(args, 0, 0, "cli.context.cancel");
    signal->store(true);
    return Value::null();
  }
  if (name == "sair" || name == "exit" || name == "codigoSaida" ||
      name == "setExitCode") {
    ModuleUtils::quantidade(args, 0, 1, "cli.context.exit");
    const auto n =
        args.empty() ? 0 : ModuleUtils::numero(args, 0, "cli.context.exit");
    if (!std::isfinite(n) || n < 0 || n > 255 || n != std::floor(n))
      throw cliArgumentError("cli: codigo de saida exige inteiro 0..255.");
    code = static_cast<int>(n);
    if (name == "sair" || name == "exit") {
      session->stopped = true;
      session->code = code;
    }
    return Value::null();
  }
  if (name == "ler" || name == "read") {
    ModuleUtils::quantidade(args, 0, 1, "cli.context.read");
    if (!args.empty())
      std::cout << ModuleUtils::texto(args, 0, "cli.context.read")
                << std::flush;
    std::string input;
    if (!ConsoleWin32::lerLinha(input))
      return Value::null();
    return Value::fromString(input);
  }
  if (name == "escrever" || name == "write" || name == "erro" ||
      name == "error") {
    ModuleUtils::quantidade(args, 1, 1, "cli.context.write");
    auto &out = (name == "erro" || name == "error") ? std::cerr : std::cout;
    out << args[0].toString() << '\n';
    return Value::null();
  }
  const bool typedLookup = name == "numero" || name == "number" ||
                           name == "texto" || name == "text" ||
                           name == "flag";
  ModuleUtils::quantidade(args, 1, typedLookup ? 2 : 1,
                          "cli.context." + name);
  const auto key = ModuleUtils::texto(args, 0, "cli.context." + name);
  Value value;
  bool found = false;
  for (const auto *group : {"args", "options"}) {
    auto o = data.objeto->obter(group);
    if (o.tipo == ValueType::OBJECT && o.objeto && o.objeto->existe(key)) {
      value = o.objeto->obter(key);
      found = true;
      break;
    }
  }
  if (!found && args.size() == 2)
    value = args[1];
  if (name == "numero" || name == "number") {
    if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero))
      throw cliArgumentError(
          "cli.context.numero: argumento nao e numero validado: " + key);
    return value;
  }
  if (name == "texto" || name == "text") {
    if (value.tipo != ValueType::STRING)
      throw cliArgumentError("cli.context.texto: argumento nao e texto: " +
                             key);
    return value;
  }
  if (name == "flag") {
    if (value.tipo != ValueType::BOOLEAN)
      throw cliArgumentError("cli.context.flag: flag nao encontrada: " + key);
    return value;
  }
  return NativeObject::executarMetodo(name, args);
}
