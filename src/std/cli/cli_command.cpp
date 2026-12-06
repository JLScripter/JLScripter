#include "std/cli/cli_command.hpp"
#include "runtime/core/function.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>

namespace {
Value option(const Value &config, const char *pt, const char *en,
             Value fallback) {
  if (config.tipo != ValueType::OBJECT || !config.objeto)
    throw cliArgumentError("cli: configuracao deve ser objeto.");
  if (std::string(pt) != en && config.objeto->existe(pt) &&
      config.objeto->existe(en))
    throw cliArgumentError("cli: campos equivalentes duplicados.");
  if (config.objeto->existe(pt))
    return config.objeto->obter(pt);
  return config.objeto->existe(en) ? config.objeto->obter(en) : fallback;
}
std::string text(const Value &value) {
  if (value.tipo != ValueType::STRING)
    throw cliArgumentError("cli: configuracao textual invalida.");
  return value.texto;
}
} // namespace
CliArgument CliArgument::config(std::string name, const Value &config,
                                bool flag) {
  if (name.rfind("--", 0) == 0)
    name.erase(0, 2);
  if (name.empty() ||
      !std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-';
      }))
    throw cliArgumentError("cli: nome de argumento/opcao invalido.");
  const std::vector<std::string> fields = {
      "obrigatorio", "required",    "tipo",        "type",
      "descricao",   "description", "valorPadrao", "defaultValue",
      "padrao",      "default",     "alias"};
  if (config.tipo != ValueType::OBJECT || !config.objeto)
    throw cliArgumentError("cli: configuracao deve ser objeto.");
  for (const auto &field : config.objeto->itens())
    if (std::find(fields.begin(), fields.end(), field.first) == fields.end())
      throw cliArgumentError("cli: campo de configuracao desconhecido: " +
                             field.first);
  CliArgument result;
  result.name = std::move(name);
  result.flag = flag;
  const auto declaredType = option(config, "tipo", "type",
                                   Value::fromString(flag ? "bool" : "texto"));
  result.type = text(declaredType);
  if (flag && result.type != "bool" && result.type != "boolean" &&
      result.type != "logico")
    throw cliArgumentError("cli: flag exige tipo Boolean.");
  const std::vector<std::string> types{
      "texto", "str",    "string", "text", "int",     "inteiro", "integer",
      "float", "number", "numero", "bool", "boolean", "logico"};
  if (std::find(types.begin(), types.end(), result.type) == types.end())
    throw cliArgumentError("cli: tipo desconhecido: " + result.type);
  result.description =
      text(option(config, "descricao", "description", Value::fromString("")));
  result.alias = text(option(config, "alias", "alias", Value::fromString("")));
  if (!result.alias.empty() &&
      (result.alias.size() != 2 || result.alias.front() != '-' ||
       !std::isalpha(static_cast<unsigned char>(result.alias[1]))))
    throw cliArgumentError("cli: alias de opcao deve ter forma -a.");
  const auto required =
      option(config, "obrigatorio", "required", Value::fromBoolean(false));
  if (required.tipo != ValueType::BOOLEAN)
    throw cliArgumentError("cli: obrigatorio deve ser Boolean.");
  result.required = required.booleano;
  std::size_t defaults = 0;
  for (const auto *name : {"valorPadrao", "defaultValue", "padrao", "default"})
    if (config.objeto->existe(name))
      ++defaults;
  if (defaults > 1)
    throw cliArgumentError("cli: valor padrao duplicado.");
  result.fallback = option(config, "valorPadrao", "defaultValue",
                           option(config, "padrao", "default", Value::null()));
  if (result.fallback.tipo != ValueType::NULL_VALUE) {
    const bool stringType = result.type == "texto" || result.type == "str" ||
                            result.type == "string" || result.type == "text";
    const bool boolType = result.type == "bool" || result.type == "boolean" ||
                          result.type == "logico";
    if ((stringType && result.fallback.tipo != ValueType::STRING) ||
        (boolType && result.fallback.tipo != ValueType::BOOLEAN) ||
        (!stringType && !boolType && result.fallback.tipo != ValueType::NUMBER))
      throw cliArgumentError("cli: valorPadrao nao corresponde ao tipo de " +
                             result.name);
    if (result.fallback.tipo == ValueType::NUMBER)
      result.convert(result.fallback.toString());
  }
  return result;
}
Value CliArgument::convert(const std::string &value) const {
  if (type == "texto" || type == "str" || type == "string" || type == "text")
    return Value::fromString(value);
  if (type == "bool" || type == "boolean" || type == "logico") {
    if (value == "true" || value == "1" || value == "sim")
      return Value::fromBoolean(true);
    if (value == "false" || value == "0" || value == "nao")
      return Value::fromBoolean(false);
  } else
    try {
      std::size_t consumed = 0;
      double number;
      if (type == "int" || type == "inteiro" || type == "integer") {
        const auto integer = std::stoll(value, &consumed);
        if (integer < -9007199254740991LL || integer > 9007199254740991LL)
          throw std::out_of_range("integer precision");
        number = static_cast<double>(integer);
      } else
        number = std::stod(value, &consumed);
      if (consumed == value.size() && std::isfinite(number))
        return Value::fromNumber(number);
    } catch (const std::exception &) {
    }
  throw cliArgumentError("cli: valor invalido para '" + name + "' (" + type +
                         ").");
}
CliCommandDefinition::CliCommandDefinition(std::string name,
                                           std::string description,
                                           CliModule::CallbackFactory factory)
    : NativeObject("cli.command"), factory(std::move(factory)),
      name(std::move(name)), description(std::move(description)) {}
bool CliCommandDefinition::possuiMetodo(const std::string &name) const {
  return name == "arg" || name == "opcao" || name == "option" ||
         name == "flag" || name == "executar" || name == "action" ||
         name == "handle" || name == "comando" || name == "command";
}
Value CliCommandDefinition::executarMetodo(const std::string &method,
                                           const std::vector<Value> &args) {
  if (method == "comando" || method == "command") {
    if (!registerChild)
      throw cliArgumentError("cli: aplicacao do subcomando foi encerrada.");
    return registerChild(args);
  }
  if (method == "executar" || method == "action" || method == "handle") {
    ModuleUtils::quantidade(args, 1, 1, "cli.command." + method);
    if (args[0].tipo != ValueType::FUNCTION || !args[0].funcao)
      throw cliArgumentError("cli.command.executar exige func ou fluxo func.");
    if (args[0].funcao->getParametros().size() > 1)
      throw cliArgumentError(
          "cli: callback de comando aceita zero parametros ou um contexto.");
    acceptsContext = !args[0].funcao->getParametros().empty();
    handler = factory(args[0].funcao);
    return Value::fromNative(shared_from_this());
  }
  if (method == "arg" || method == "opcao" || method == "option" ||
      method == "flag") {
    ModuleUtils::quantidade(args, 1, 2, "cli.command." + method);
    const auto config =
        args.size() == 2 ? args[1] : Value::fromObject(new Object());
    const auto entry = CliArgument::config(
        ModuleUtils::texto(args, 0, "cli.command." + method), config,
        method == "flag");
    if (method != "arg" && (entry.name == "help" || entry.name == "version" ||
                            entry.alias == "-h"))
      throw cliArgumentError("cli: opcao reservada.");
    auto &group = method == "arg" ? positional : options;
    for (const auto &current : group)
      if (current.name == entry.name ||
          (!entry.alias.empty() && current.alias == entry.alias))
        throw cliArgumentError("cli: argumento ou alias duplicado: " +
                               entry.name);
    if (method == "arg" && !positional.empty() && !positional.back().required &&
        entry.required)
      throw cliArgumentError(
          "cli: argumento obrigatorio nao pode vir depois de opcional.");
    group.push_back(entry);
    return Value::fromNative(shared_from_this());
  }
  return NativeObject::executarMetodo(method, args);
}
