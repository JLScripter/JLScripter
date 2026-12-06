#include "std/cli/cli_session.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/repl/completion_engine.hpp"
#include "application/cli/repl/line_editor.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/repl_history.hpp"
#include "network/http/server/http_server.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/io/standard_input.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/cli/cli_app.hpp"
#include "std/common/module_utils.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_renderer.hpp"
#include "std/style/style_schema.hpp"
#include "tooling/package/package_metadata.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>

CliSession::ParsedLine CliSession::parse(const std::string &line) {
  ParsedLine out;
  std::string word;
  char quote = 0;
  bool started = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const auto c = line[i];
    if (c == '\\' && quote != '\'' && i + 1 < line.size() &&
        (line[i + 1] == '\\' || line[i + 1] == '"' ||
         (!quote && std::isspace(static_cast<unsigned char>(line[i + 1]))))) {
      word += line[++i];
      started = true;
      continue;
    }
    if (quote) {
      if (c == quote)
        quote = 0;
      else
        word += c;
      started = true;
    } else if (c == '\'' || c == '"') {
      quote = c;
      started = true;
    } else if (std::isspace(static_cast<unsigned char>(c))) {
      if (started) {
        out.words.push_back(word);
        word.clear();
        started = false;
      }
    } else {
      word += c;
      started = true;
    }
  }
  out.complete = quote == 0;
  if (started)
    out.words.push_back(word);
  return out;
}
CliSession::StyleScope::StyleScope(std::shared_ptr<const StyleMetadata> style) {
  if (!style || jls::io::inputOverride || !ConsoleWin32::stdoutInterativo() ||
      !ConsoleWin32::suporteAnsi() || !terminalStyleOutputEnabled())
    return;
  auto prefix = TerminalStyleRenderer().render(*style->toUIStyle());
  if (prefix.size() >= 4 &&
      prefix.compare(prefix.size() - 4, 4, "\x1b[0m") == 0)
    prefix.resize(prefix.size() - 4);
  if (!prefix.empty()) {
    std::cout << prefix;
    active = true;
  }
}
CliSession::StyleScope::~StyleScope() {
  if (active)
    std::cout << "\x1b[0m" << std::flush;
}
Value CliApp::setStyle(const std::vector<Value> &args) {
  ModuleUtils::quantidade(args, 1, 2, "cli.style");
  Value source = args[0];
  if (auto object = std::dynamic_pointer_cast<StyleObject>(source.nativo))
    source = Value::fromOwnedObject(
        StyleMetadata::fromStyleObject(*object)->toObject());
  if (source.tipo != ValueType::OBJECT || !source.objeto)
    throw cliArgumentError("cli.style exige objeto de estilo.");
  std::string policy = "warn";
  if (args.size() > 1) {
    if (args[1].tipo != ValueType::OBJECT || !args[1].objeto ||
        args[1].objeto->tamanho() != 1 ||
        !args[1].objeto->existe("unsupported"))
      throw cliArgumentError(
          "cli.style politica exige {unsupported: warn|ignore|error}.");
    auto v = args[1].objeto->obter("unsupported");
    if (v.tipo != ValueType::STRING)
      throw cliArgumentError("cli.style politica deve ser texto.");
    policy = v.texto;
  }
  if (policy != "warn" && policy != "ignore" && policy != "error")
    throw cliArgumentError("cli.style politica desconhecida.");
  auto compatible = std::make_shared<Object>();
  std::vector<std::string> warnings;
  for (auto &name : source.objeto->ordem()) {
    const auto property = StyleSchema::resolve(name);
    const auto value = source.objeto->obter(name);
    StyleSchema::validate(property, value);
    if (!StyleSchema::supportsContext(property, "terminal")) {
      auto message = "CliStyleUnsupported: console nao aplica '" + name + "'.";
      if (policy == "error")
        throw cliArgumentError(message);
      if (policy == "warn")
        warnings.push_back(message);
      continue;
    }
    compatible->definir(name, value);
  }
  auto style = StyleMetadata::fromObject(compatible.get());
  // Validate with the real renderer even when ANSI output is disabled.
  TerminalStyleRenderer().render(*style->toUIStyle());
  terminalStyle = std::move(style);
  styleWarnings = std::move(warnings);
  for (auto &message : styleWarnings)
    std::cerr << message << '\n';
  return Value::null();
}
Value CliApp::capabilities() const {
  auto o = std::make_shared<Object>();
  const auto cap = jls::terminal::TerminalBackend::detect();
  o->definir("renderer",
             Value::fromString(cap.ansi ? "console-ansi" : "console"));
  o->definir("host", Value::fromString(cap.name()));
  o->definir("ansi",
             Value::fromBoolean(cap.ansi && terminalStyleOutputEnabled()));
  o->definir("graphical", Value::fromBoolean(false));
  o->definir("utf8", Value::fromBoolean(true));
  o->definir("history", Value::fromBoolean(true));
  o->definir("completion", Value::fromBoolean(true));
  o->definir("columns", Value::fromNumber(cap.columns));
  auto properties = std::make_shared<List>();
  for (auto &p : StyleSchema::propertiesForContext("terminal"))
    properties->adicionar(Value::fromString(p.name));
  o->definir("styleProperties", Value::fromOwnedLista(std::move(properties)));
  auto warnings = std::make_shared<List>();
  for (auto &s : styleWarnings)
    warnings->adicionar(Value::fromString(s));
  o->definir("warnings", Value::fromOwnedLista(std::move(warnings)));
  return Value::fromOwnedObject(std::move(o));
}
Value CliApp::interactive() {
  if (!CliModule::argumentos().empty())
    return executar(CliModule::argumentos());
  std::vector<std::string> history;
  if (!historyFile.empty() &&
      std::filesystem::is_regular_file(std::filesystem::u8path(historyFile))) {
    jls::packages::JsonDocument doc(jls::packages::readText(
        std::filesystem::u8path(historyFile), 1024 * 1024));
    if (doc.value.tipo != ValueType::LISTA || !doc.value.lista)
      throw cliArgumentError("cli: historico deve ser uma lista JSON.");
    for (auto &v : doc.value.lista->valores)
      if (v.tipo == ValueType::STRING && history.size() < 1000)
        history.push_back(v.texto);
  }
  std::vector<std::string> names{"help", "ajuda", "clear",  "limpar",
                                 "exit", "sair",  "version"};
  std::vector<CliCommand> metadata;
  for (auto &p : comandos) {
    names.push_back(p.first);
    names.insert(names.end(), p.second->aliases.begin(),
                 p.second->aliases.end());
    CliCommand command{p.first, p.second->aliases, p.second->description, {}};
    for (auto &option : p.second->options) {
      command.options.push_back("--" + option.name);
      if (!option.alias.empty())
        command.options.push_back(option.alias);
    }
    for (auto &option : opcoes)
      command.options.push_back("--" + option.first);
    command.options.push_back("--help");
    metadata.push_back(std::move(command));
  }
  jls::repl::CompletionEngine completion({}, names, {}, metadata, history);
  const bool nativeInput =
      ConsoleWin32::stdinInterativo() && !jls::io::inputOverride;
  std::unique_ptr<jls::terminal::TerminalOutput> output;
  std::unique_ptr<jls::terminal::TerminalBackend> backend;
  if (nativeInput) {
    output = std::make_unique<jls::terminal::TerminalOutput>();
    backend = jls::terminal::TerminalBackend::create();
  }
  std::string block;
  int lastCode = 0;
  while (!session->stopped) {
    std::string line;
    if (nativeInput) {
      jls::repl::ReplLineEditor editor(
          *output, history,
          [&](const std::string &text, std::size_t cursor) {
            for (auto &name : names)
              if (name.find(' ') != std::string::npos &&
                  name.rfind(text.substr(0, cursor), 0) == 0)
                return jls::repl::CompletionResult{0, cursor, {name}};
            return completion.complete(text, cursor);
          },
          {}, {}, backend.get());
      auto result =
          editor.read(jls::repl::safeMetadata(block.empty() ? prompt : "... "));
      if (result.kind == jls::repl::LineReadResult::Kind::Eof)
        break;
      if (result.kind == jls::repl::LineReadResult::Kind::Cancel) {
        block.clear();
        continue;
      }
      line = result.text;
    } else if (!ConsoleWin32::lerLinha(line))
      break;
    if (block.size() + line.size() > 65536)
      throw cliArgumentError("cli: comando multilinha excede 64 KiB.");
    if (!block.empty())
      block += '\n';
    block += line;
    auto parsed = CliSession::parse(block);
    if (!parsed.complete)
      continue;
    if (parsed.words.empty()) {
      block.clear();
      continue;
    }
    const auto entered = block;
    block.clear();
    const auto &command = parsed.words.front();
    if (command == "exit" || command == "sair") {
      session->stopped = true;
      session->code = 0;
      break;
    }
    if (command == "help" || command == "ajuda") {
      ajuda();
      continue;
    }
    if (command == "clear" || command == "limpar") {
      ConsoleWin32::limparTela();
      continue;
    }
    if (command == "version") {
      std::cout << versaoApp << '\n';
      continue;
    }
    if (!ReplHistory::isSensitive(entered)) {
      history.push_back(entered);
      if (history.size() > 1000)
        history.erase(history.begin());
    }
    if (backend)
      backend->activateExecution();
    try {
      lastCode = static_cast<int>(executar(parsed.words).numero);
    } catch (const std::exception &e) {
      lastCode = 2;
      std::cerr << e.what() << '\n';
    }
    if (TimeRuntime::paradaFoiSolicitada() || HttpServer::paradaSolicitada()) {
      lastCode = 130;
      TimeRuntime::limparParadaSolicitada();
      HttpServer::limparParadaSolicitada();
    }
  }
  if (!historyFile.empty()) {
    auto values = std::make_shared<List>();
    for (auto &s : history)
      values->adicionar(Value::fromString(s));
    jls::packages::writeText(std::filesystem::u8path(historyFile),
                             Value::fromOwnedLista(std::move(values)).toJson());
  }
  return Value::fromNumber(session->stopped ? session->code : lastCode);
}
