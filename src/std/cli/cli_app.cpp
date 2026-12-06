#include "std/cli/cli_app.hpp"
#include "runtime/concurrency/async_value.hpp"
#include "runtime/core/function.hpp"
#include "runtime/execution/exit_status.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/cli/cli_session.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iostream>
#include <set>
#include <sstream>

namespace {
std::string field(const Value &config, const char *pt, const char *en,
                  const std::string &fallback = "") {
  if (config.tipo != ValueType::OBJECT || !config.objeto)
    throw cliArgumentError("cli: configuracao deve ser objeto.");
  if (std::string(pt) != en && config.objeto->existe(pt) &&
      config.objeto->existe(en))
    throw cliArgumentError("cli: campos equivalentes duplicados.");
  const auto name = config.objeto->existe(pt) ? pt : en;
  if (!config.objeto->existe(name))
    return fallback;
  const auto value = config.objeto->obter(name);
  if (value.tipo != ValueType::STRING)
    throw cliArgumentError(std::string("cli: campo textual invalido: ") + name);
  return value.texto;
}
std::string usage(const std::string &app, const CliCommandDefinition &command) {
  std::string result = app + " " + command.name;
  for (const auto &entry : command.positional)
    result +=
        entry.required ? " <" + entry.name + ">" : " [" + entry.name + "]";
  return result + " [opcoes]";
}
} // namespace
CliApp::CliApp(std::string name, CliModule::CallbackFactory factory)
    : NativeObject("cli.app"), nomeApp(std::move(name)),
      callbackFactory(std::move(factory)) {
  if (nomeApp.empty())
    throw cliArgumentError("cli: nome da aplicacao nao pode ser vazio.");
}
CliApp::CliApp(const Value &config, CliModule::CallbackFactory factory)
    : CliApp(field(config, "nome", "name"), std::move(factory)) {
  versaoApp = field(config, "versao", "version");
  descricaoApp = field(config, "descricao", "description");
  mode = field(config, "modo", "mode", "once");
  if (mode == "interativo")
    mode = "interactive";
  if (mode == "comando" || mode == "command")
    mode = "once";
  if (mode != "once" && mode != "interactive")
    throw cliArgumentError(
        "cli: modo deve ser once/command ou interativo/interactive.");
  prompt = field(config, "prompt", "prompt", nomeApp + "> ");
  historyFile = field(config, "historico", "historyFile");
}
bool CliApp::possuiMetodo(const std::string &name) const {
  return name == "comando" || name == "command" || name == "arg" ||
         name == "flag" || name == "opcao" || name == "option" ||
         name == "versao" || name == "version" || name == "executar" ||
         name == "run" || name == "iniciar" || name == "start" ||
         name == "ajuda" || name == "help" || name == "style" ||
         name == "estilo" || name == "capacidades" || name == "capabilities" ||
         name == "parar" || name == "stop";
}
void CliApp::ajuda() const {
  std::cout << nomeApp << (versaoApp.empty() ? "" : " " + versaoApp) << '\n';
  if (!descricaoApp.empty())
    std::cout << descricaoApp << '\n';
  std::cout << "\nUso: " << nomeApp << " <comando> [opcoes]\n\nComandos:\n";
  for (const auto &name : ordemComandos) {
    const auto &command = *comandos.at(name);
    std::cout << "  " << usage(nomeApp, command);
    if (!command.description.empty())
      std::cout << "  " << command.description;
    std::cout << '\n';
    for (const auto &option : command.options)
      std::cout << "    --" << option.name
                << (option.alias.empty() ? "" : " (" + option.alias + ")")
                << (option.flag ? "" : " <" + option.type + ">") << "  "
                << option.description << '\n';
  }
  for (const auto &name : ordemOpcoes) {
    const auto &option = opcoes.at(name);
    std::cout << "  --" << name << (option.flag ? "" : " <" + option.type + ">")
              << "  " << option.description << '\n';
  }
  std::cout << "  --help\n  --version\n";
}
Value CliApp::executar(const std::vector<std::string> &args) {
  CliSession::StyleScope presentation(terminalStyle);
  session->stopped = false;
  session->code = 0;
  if (args.empty() || args[0] == "--help" || args[0] == "-h") {
    ajuda();
    return Value::fromNumber(0);
  }
  if (args[0] == "--version") {
    std::cout << versaoApp << '\n';
    return Value::fromNumber(0);
  }
  std::shared_ptr<CliCommandDefinition> selected;
  std::size_t selectedWords = 0;
  for (const auto &entry : comandos) {
    auto names = entry.second->aliases;
    names.push_back(entry.first);
    for (const auto &name : names) {
      std::istringstream words(name);
      std::vector<std::string> parts;
      std::string word;
      while (words >> word)
        parts.push_back(word);
      if (parts.size() > selectedWords && parts.size() <= args.size() &&
          std::equal(parts.begin(), parts.end(), args.begin())) {
        selected = entry.second;
        selectedWords = parts.size();
      }
    }
  }
  if (!selected)
    throw cliArgumentError("cli: comando desconhecido: " + args[0]);
  const auto &command = *selected;
  std::vector<CliArgument> definitions;
  for (const auto &key : ordemOpcoes)
    definitions.push_back(opcoes.at(key));
  definitions.insert(definitions.end(), command.options.begin(),
                     command.options.end());
  std::set<std::string> names, aliases;
  for (const auto &entry : definitions)
    if (!names.insert(entry.name).second ||
        (!entry.alias.empty() && !aliases.insert(entry.alias).second))
      throw cliArgumentError("cli: opcao/alias global conflita com comando: " +
                             entry.name);
  auto values = std::make_shared<Object>(),
       arguments = std::make_shared<Object>(),
       flags = std::make_shared<Object>();
  auto positionals = std::make_shared<List>();
  std::set<std::string> supplied;
  bool positionalOnly = false;
  for (const auto &entry : definitions) {
    const auto initial =
        entry.flag && entry.fallback.tipo == ValueType::NULL_VALUE
            ? Value::fromBoolean(false)
            : entry.fallback;
    values->definir(entry.name, initial);
    if (entry.flag)
      flags->definir(entry.name, initial);
  }
  for (std::size_t i = selectedWords; i < args.size(); ++i) {
    if (!positionalOnly && (args[i] == "--help" || args[i] == "-h")) {
      ajuda();
      return Value::fromNumber(0);
    }
    if (!positionalOnly && args[i] == "--") {
      positionalOnly = true;
      continue;
    }
    double number = 0;
    const auto numeric = std::from_chars(
        args[i].data(), args[i].data() + args[i].size(), number);
    const bool negativeNumber = !args[i].empty() && args[i].front() == '-' &&
                                numeric.ec == std::errc{} &&
                                numeric.ptr == args[i].data() + args[i].size();
    const bool looksOption = !positionalOnly && args[i].size() > 1 &&
                             args[i][0] == '-' && !negativeNumber;
    if (!looksOption) {
      positionals->adicionar(Value::fromString(args[i]));
      continue;
    }
    const auto equal = args[i].find('=');
    const auto key = args[i].substr(0, equal);
    const auto found = std::find_if(
        definitions.begin(), definitions.end(), [&](const auto &entry) {
          return key == "--" + entry.name ||
                 (!entry.alias.empty() && key == entry.alias);
        });
    if (found == definitions.end())
      throw cliArgumentError("cli: opcao desconhecida: " + key + "\nUso: " +
                             usage(nomeApp,

                                   command));
    if (!supplied.insert(found->name).second)
      throw cliArgumentError("cli: opcao duplicada: " + key);
    Value value;
    if (found->flag)
      value = equal == std::string::npos
                  ? Value::fromBoolean(true)
                  : found->convert(args[i].substr(equal + 1));
    else {
      std::string text;
      if (equal != std::string::npos)
        text = args[i].substr(equal + 1);
      else {
        if (++i >= args.size() || args[i].rfind("--", 0) == 0)
          throw cliArgumentError("cli: " + key + " exige um valor.\nUso: " +
                                 usage(nomeApp,

                                       command));
        text = args[i];
      }
      value = found->convert(text);
    }
    values->definir(found->name, value);
    if (found->flag)
      flags->definir(found->name, value);
  }
  for (const auto &entry : definitions)
    if (entry.required && !supplied.count(entry.name) &&
        entry.fallback.tipo == ValueType::NULL_VALUE)
      throw cliArgumentError("Opcao obrigatoria ausente: --" + entry.name +
                             "\nUso: " +
                             usage(nomeApp,

                                   command));
  if (!command.legacy &&
      positionals->valores.size() > command.positional.size())
    throw cliArgumentError("cli: argumentos posicionais em excesso.\nUso: " +
                           usage(nomeApp,

                                 command));
  for (std::size_t i = 0; i < command.positional.size(); ++i) {
    const auto &entry = command.positional[i];
    if (i < positionals->valores.size())
      arguments->definir(entry.name,
                         entry.convert(positionals->valores[i].texto));
    else if (entry.required && entry.fallback.tipo == ValueType::NULL_VALUE)
      throw cliArgumentError("Argumento obrigatorio ausente: " + entry.name +
                             "\nUso: " +
                             usage(nomeApp,

                                   command));
    else
      arguments->definir(entry.name, entry.fallback);
  }
  if (!command.handler)
    throw cliArgumentError("cli: comando sem callback executar: " +
                           command.name);
  values->definir("posicionais", Value::fromOwnedLista(positionals));
  Value context;
  {
    auto ctx = std::make_shared<Object>();
    // Traditional callbacks keep direct option access (args.nome), while new
    // callbacks also receive the typed context API and structured groups.
    for (auto &entry : values->itens())
      ctx->definir(entry.first, entry.second);
    ctx->definir("comando", Value::fromString(command.name));
    ctx->definir("command", Value::fromString(command.name));
    ctx->definir("args", Value::fromOwnedObject(arguments));
    ctx->definir("opcoes", Value::fromOwnedObject(values));
    ctx->definir("options", Value::fromOwnedObject(values));
    ctx->definir("flags", Value::fromOwnedObject(flags));
    context = Value::fromOwnedObject(ctx);
  }
  auto signal = std::make_shared<std::atomic<bool>>(false);
  jls::cancellation::Scope cancellation(signal);
  auto ctx = std::make_shared<CliContext>(context, session, signal);
  Value result;
  try {
    result = command.handler(command.acceptsContext
                                 ? std::vector<Value>{Value::fromNative(ctx)}
                                 : std::vector<Value>{});
    jls::cancellation::check();
  } catch (const jls::cancellation::Cancelled &) {
    return Value::fromNumber(130);
  }
  if (result.tipo == ValueType::NATIVE_OBJECT)
    if (const auto pending =
            std::dynamic_pointer_cast<AsyncValue>(result.nativo))
      result = pending->context()->await(pending);
  if (result.tipo == ValueType::NUMBER) {
    if (!std::isfinite(result.numero) ||
        result.numero != std::floor(result.numero) || result.numero < 0 ||
        result.numero > 255)
      throw cliArgumentError(
          "cli: callback deve retornar codigo inteiro entre 0 e 255.");
    return result;
  }
  return Value::fromNumber(session->stopped ? session->code : ctx->code);
}
Value CliApp::executarMetodo(const std::string &method,
                             const std::vector<Value> &args) {
  if (method == "style" || method == "estilo")
    return setStyle(args);
  if (method == "capacidades" || method == "capabilities") {
    ModuleUtils::quantidade(args, 0, 0, "cli.capabilities");
    return capabilities();
  }
  if (method == "parar" || method == "stop") {
    ModuleUtils::quantidade(args, 0, 1, "cli.stop");
    double code = args.empty() ? 0 : ModuleUtils::numero(args, 0, "cli.stop");
    if (!std::isfinite(code) || code < 0 || code > 255 ||
        code != std::floor(code))
      throw cliArgumentError("cli.stop exige codigo 0..255.");
    session->stopped = true;
    session->code = static_cast<int>(code);
    return Value::null();
  }
  if (method == "comando" || method == "command") {
    ModuleUtils::quantidade(args, 1, 2, "cli.comando");
    const bool config = args[0].tipo == ValueType::OBJECT;
    const auto name = config ? field(args[0], "nome", "name")
                             : ModuleUtils::texto(args, 0, "cli.comando");
    if (name.empty() || name.front() == '-' || name.front() == ' ' ||
        name.back() == ' ' || name.find("  ") != std::string::npos ||
        name.find_first_of("\t\r\n") != std::string::npos || name.size() > 192)
      throw cliArgumentError("cli: nome de comando invalido.");
    for (const auto *reserved :
         {"help", "ajuda", "version", "exit", "sair", "clear", "limpar"})
      if (name == reserved)
        throw cliArgumentError("cli: nome reservado: " + name);
    if (comandos.count(name))
      throw cliArgumentError("cli: comando duplicado: " + name);
    std::string description =
        config ? field(args[0], "descricao", "description") : "";
    const bool legacy = args.size() == 2 && args[1].tipo == ValueType::FUNCTION;
    if (args.size() == 2 && !legacy)
      description = ModuleUtils::texto(args, 1, "cli.comando");
    auto command = std::make_shared<CliCommandDefinition>(name, description,
                                                          callbackFactory);
    command->legacy = legacy;
    const auto weak = weak_from_this();
    command->registerChild = [weak, name](const std::vector<Value> &values) {
      auto app = weak.lock();
      if (!app)
        throw cliArgumentError("cli: aplicacao do subcomando foi encerrada.");
      ModuleUtils::quantidade(values, 1, 2, "cli.command.command");
      auto forwarded = values;
      if (values[0].tipo == ValueType::STRING)
        forwarded[0] = Value::fromString(name + " " + values[0].texto);
      else
        throw cliArgumentError("cli: subcomando exige nome textual.");
      return app->executarMetodo("command", forwarded);
    };
    if (legacy) {
      if (args[1].funcao->getParametros().size() > 1)
        throw cliArgumentError(
            "cli: callback de comando aceita zero parametros ou um contexto.");
      command->acceptsContext = !args[1].funcao->getParametros().empty();
      command->handler = callbackFactory(args[1].funcao);
    }
    if (config && args[0].objeto->existe("aliases")) {
      const auto alias = args[0].objeto->obter("aliases");
      if (alias.tipo != ValueType::LISTA || !alias.lista)
        throw cliArgumentError("cli: aliases devem ser lista de textos.");
      for (const auto &value : alias.lista->valores) {
        if (value.tipo != ValueType::STRING || value.texto.empty() ||
            value.texto.front() == '-' ||
            value.texto.find_first_of(" \r\n\t") != std::string::npos)
          throw cliArgumentError("cli: alias de comando invalido.");
        command->aliases.push_back(value.texto);
      }
    }
    std::set<std::string> proposed{name};
    for (const auto &alias : command->aliases)
      if (!proposed.insert(alias).second)
        throw cliArgumentError("cli: alias duplicado: " + alias);
    for (const auto &entry : comandos) {
      if (proposed.count(entry.first))
        throw cliArgumentError("cli: alias conflita com comando: " +
                               entry.first);
      for (const auto &alias : entry.second->aliases)
        if (proposed.count(alias))
          throw cliArgumentError("cli: alias de comando duplicado: " + alias);
    }
    comandos.emplace(name, command);
    ordemComandos.push_back(name);
    return legacy ? Value::null() : Value::fromNative(command);
  }
  if (method == "arg" || method == "flag" || method == "opcao" ||
      method == "option") {
    ModuleUtils::quantidade(args, 2, 2, "cli." + method);
    auto entry =
        CliArgument::config(ModuleUtils::texto(args, 0, "cli." + method),
                            args[1], method == "flag");
    if (entry.name == "help" || entry.name == "version" || entry.alias == "-h")
      throw cliArgumentError("cli: opcao reservada.");
    if (opcoes.count(entry.name))
      throw cliArgumentError("cli: opcao global duplicada: " + entry.name);
    for (const auto &existing : opcoes)
      if (!entry.alias.empty() && entry.alias == existing.second.alias)
        throw cliArgumentError("cli: alias global duplicado: " + entry.alias);
    ordemOpcoes.push_back(entry.name);
    opcoes.emplace(entry.name, std::move(entry));
    return Value::null();
  }
  if (method == "versao" || method == "version") {
    ModuleUtils::quantidade(args, 1, 1, "cli." + method);
    versaoApp = ModuleUtils::texto(args, 0, "cli." + method);
    return Value::null();
  }
  if (method == "ajuda" || method == "help") {
    ModuleUtils::quantidade(args, 0, 0, "cli." + method);
    ajuda();
    return Value::null();
  }
  if (method == "executar" || method == "run" || method == "iniciar" ||
      method == "start") {
    ModuleUtils::quantidade(args, 0, 1, "cli." + method);
    if (args.empty()) {
      session->stopped = false;
      session->code = 0;
      auto result = mode == "interactive" ? interactive()
                                          : executar(CliModule::argumentos());
      jls::execution::applicationExitCode = static_cast<int>(result.numero);
      return result;
    }
    if (args[0].tipo != ValueType::LISTA || !args[0].lista)
      throw cliArgumentError(
          "cli.iniciar exige uma lista opcional de argumentos.");
    std::vector<std::string> argv;
    for (const auto &value : args[0].lista->valores) {
      if (value.tipo != ValueType::STRING)
        throw cliArgumentError("cli: argv exige textos.");
      argv.push_back(value.texto);
    }
    return executar(argv);
  }
  return NativeObject::executarMetodo(method, args);
}
