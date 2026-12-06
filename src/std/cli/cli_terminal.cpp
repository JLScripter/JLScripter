#include "std/cli/cli_terminal.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/console.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/repl/line_buffer.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/terminal/shell_task.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/native_object.hpp"
#include "std/cli/cli_module.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace {
std::string read(const std::string &prompt, bool password = false) {
  std::cout << prompt << std::flush;
  std::string value;
  if (!ConsoleWin32::lerLinha(value, password))
    throw std::runtime_error(
        "CliInputError: fim da entrada ou leitura cancelada.");
  return value;
}
const std::map<std::string, ColorToken> &palette() {
  static const std::map<std::string, ColorToken> palette{
      {"verde", ColorToken::Success},   {"green", ColorToken::Success},
      {"vermelho", ColorToken::Error},  {"red", ColorToken::Error},
      {"amarelo", ColorToken::Warning}, {"yellow", ColorToken::Warning},
      {"azul", ColorToken::Info},       {"blue", ColorToken::Info},
      {"roxo", ColorToken::AI},         {"purple", ColorToken::AI},
      {"cinza", ColorToken::Muted},     {"gray", ColorToken::Muted}};
  return palette;
}
ColorToken color(const std::string &name) {
  const auto &colors = palette();
  const auto found = colors.find(name);
  if (found == colors.end())
    throw cliArgumentError("cli.cor: cor desconhecida: " + name);
  return found->second;
}
class CliLoading final : public NativeObject {
  std::string message;
  std::unique_ptr<jls::terminal::ShellTask> task;

public:
  explicit CliLoading(std::string message)
      : NativeObject("cli.loading"), message(std::move(message)) {}
  bool possuiMetodo(const std::string &name) const override {
    return name == "iniciar" || name == "start" || name == "atualizar" ||
           name == "update" || name == "sucesso" || name == "success" ||
           name == "erro" || name == "error" || name == "parar" ||
           name == "stop";
  }
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override {
    if (name == "iniciar" || name == "start") {
      ModuleUtils::quantidade(args, 0, 0, "cli.loading." + name);
      if (!task) {
        const auto settings = ConfigManager::carregar().terminal;
        task = std::make_unique<jls::terminal::ShellTask>(
            ConsoleWin32::stdoutInterativo() && settings.effectsEnabled &&
                settings.spinner && settings.effectsSpeed != "off",

            message,
            settings.effectsSpeed == "fast"      ? 60
            : settings.effectsSpeed == "relaxed" ? 160
                                                 : 100,
            ConsoleWin32::suporteAnsi());
      }
      return Value::null();
    }
    if (name == "atualizar" || name == "update") {
      ModuleUtils::quantidade(args, 1, 1, "cli.loading." + name);
      message = ModuleUtils::texto(args, 0, "cli.loading." + name);
      if (task)
        task->update(message);
      return Value::null();
    }
    if (name == "parar" || name == "stop") {
      ModuleUtils::quantidade(args, 0, 0, "cli.loading." + name);
      task.reset();
      return Value::null();
    }
    if (name == "sucesso" || name == "success" || name == "erro" ||
        name == "error") {
      ModuleUtils::quantidade(args, 1, 1, "cli.loading." + name);
      const auto text = ModuleUtils::texto(args, 0, "cli.loading." + name);
      task.reset();
      if (name == "erro" || name == "error")
        TerminalConsole::erro(text);
      else
        TerminalConsole::sucesso(text);
      return Value::null();
    }
    return NativeObject::executarMetodo(name, args);
  }
};
class CliProgress final : public NativeObject {
  double total, current = 0;
  void paint(bool finished = false) const {
    const double percent = (current / total) * 100;
    const int cells = std::clamp(static_cast<int>(percent / 5), 0, 20);
    if (ConsoleWin32::stdoutInterativo())
      std::cout << '\r';
    std::cout << ThemeManager::aplicar(ColorToken::Success,
                                       "[" + std::string(cells, '#') +
                                           std::string(20 - cells, '-') + "] ")
              << static_cast<int>(percent) << "%";
    if (finished || !ConsoleWin32::stdoutInterativo())
      std::cout << '\n';
    std::cout << std::flush;
  }

public:
  explicit CliProgress(double total)
      : NativeObject("cli.progress"), total(total) {
    if (!std::isfinite(total) || total <= 0)
      throw cliArgumentError(
          "cli.progresso: total deve ser positivo e finito.");
  }
  bool possuiMetodo(const std::string &name) const override {
    return name == "atualizar" || name == "update" || name == "incrementar" ||
           name == "increment" || name == "finalizar" || name == "finish";
  }
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override {
    if (name == "finalizar" || name == "finish") {
      ModuleUtils::quantidade(args, 0, 0, "cli.progresso." + name);
      current = total;
      paint(true);
      return Value::null();
    }
    if (possuiMetodo(name)) {
      ModuleUtils::quantidade(args, 1, 1, "cli.progresso." + name);
      const auto amount = ModuleUtils::numero(args, 0, "cli.progresso." + name);
      const double next = name == "incrementar" || name == "increment"
                              ? current + amount
                              : amount;
      if (!std::isfinite(next) || next < 0 || next > total)
        throw cliArgumentError("cli.progresso: valor fora de 0..total.");
      current = next;
      paint();
      return Value::null();
    }
    return NativeObject::executarMetodo(name, args);
  }
};
std::string cell(const Value &value, int width) {
  auto text = jls::repl::safeMetadata(value.toString());
  while (jls::repl::unicode::width(text) > width)
    text.resize(jls::repl::unicode::previous(text, text.size()));
  text.append(std::max(0, width - jls::repl::unicode::width(text)), ' ');
  return text;
}
} // namespace
void CliTerminal::registerMethods(Module &module) {
  FunctionSpec ask;
  ask.name = "perguntar";
  ask.aliases = {"ask", "prompt"};
  ask.parameters = {ParameterSpec("text", {ValueType::STRING})};
  ask.returns.types = {ValueType::STRING};
  module.definirNativo(std::move(ask), [](const auto &args) {
    return Value::fromString(read(args[0].texto));
  });
  FunctionSpec password;
  password.name = "senha";
  password.aliases = {"password"};
  password.parameters = {ParameterSpec("text", {ValueType::STRING})};
  password.returns.types = {ValueType::STRING};
  module.definirNativo(std::move(password), [](const auto &args) {
    return Value::fromString(read(args[0].texto, true));
  });
  FunctionSpec confirm;
  confirm.name = "confirmar";
  confirm.aliases = {"confirm"};
  confirm.parameters = {ParameterSpec("text", {ValueType::STRING})};
  confirm.returns.types = {ValueType::BOOLEAN};
  module.definirNativo(std::move(confirm), [](const auto &args) {
    const auto value = read(args[0].texto + " [y/N] ");
    if (value == "y" || value == "Y" || value == "s" || value == "S" ||
        value == "sim" || value == "yes")
      return Value::fromBoolean(true);
    if (value.empty() || value == "n" || value == "N" || value == "nao" ||
        value == "no")
      return Value::fromBoolean(false);
    throw cliArgumentError("cli.confirmar: responda y/sim ou n/nao.");
  });
  for (bool multiple : {false, true}) {
    FunctionSpec spec;
    spec.name = multiple ? "selecionarVarios" : "selecionar";
    spec.aliases = {multiple ? "selectMany" : "select"};
    spec.parameters = {ParameterSpec("text", {ValueType::STRING}),
                       ParameterSpec("options", {ValueType::LISTA})};
    module.definirNativo(std::move(spec), [multiple](const auto &args) {
      const auto &choices = args[1].lista->valores;
      if (choices.empty())
        throw cliArgumentError("cli.selecionar: lista de opcoes vazia.");
      for (std::size_t i = 0; i < choices.size(); ++i)
        std::cout << i + 1 << ". "
                  << jls::repl::safeMetadata(choices[i].toString()) << '\n';
      const auto answer = read(args[0].texto + " ");
      std::istringstream input(answer);
      std::string part;
      auto result = std::make_shared<List>();
      std::set<std::size_t> seen;
      while (std::getline(input, part, ',')) {
        std::size_t used = 0;
        unsigned long index;
        try {
          index = std::stoul(part, &used);
        } catch (const std::exception &) {
          throw cliArgumentError("cli.selecionar: informe indices numericos.");
        }
        if (part.find_first_not_of(" \t", used) != std::string::npos ||
            index < 1 || index > choices.size())
          throw cliArgumentError("cli.selecionar: indice fora da lista.");
        if (seen.insert(index).second)
          result->adicionar(choices[index - 1]);
      }
      if (result->valores.empty() || (!multiple && result->valores.size() != 1))
        throw cliArgumentError("cli.selecionar: selecao invalida.");
      return multiple ? Value::fromOwnedLista(result) : result->valores[0];
    });
  }
  for (const auto &entry :
       std::vector<std::pair<std::string, std::string>>{{"escrever", "write"},
                                                        {"sucesso", "success"},
                                                        {"erro", "error"},
                                                        {"aviso", "warning"},
                                                        {"info", "info"},
                                                        {"titulo", "title"}}) {
    FunctionSpec spec;
    spec.name = entry.first;
    if (entry.first != entry.second)
      spec.aliases = {entry.second};
    spec.parameters = {ParameterSpec("text", {ValueType::STRING})};
    module.definirNativo(std::move(spec),
                         [name = entry.first](const auto &args) {
                           if (name == "escrever")
                             std::cout << args[0].texto << '\n';
                           else if (name == "sucesso")
                             TerminalConsole::sucesso(args[0].texto);
                           else if (name == "erro")
                             TerminalConsole::erro(args[0].texto);
                           else if (name == "aviso")
                             TerminalConsole::aviso(args[0].texto);
                           else if (name == "titulo")
                             TerminalConsole::titulo(args[0].texto);
                           else
                             TerminalConsole::info(args[0].texto);
                           return Value::null();
                         });
  }
  module.definirNativo("limpar", [](const auto &args) {
    ModuleUtils::quantidade(args, 0, 0, "cli.limpar");
    TerminalConsole::limpar();
    return Value::null();
  });
  module.definirAliasNativo("clear", "limpar");
  module.definirNativo("cor", [](const auto &args) {
    ModuleUtils::quantidade(args, 2, 2, "cli.cor");
    return Value::fromString(
        ThemeManager::aplicar(color(ModuleUtils::texto(args, 1, "cli.cor")),
                              ModuleUtils::texto(args, 0, "cli.cor")));
  });
  module.definirAliasNativo("color", "cor");
  for (const auto &entry : palette()) {
    const auto name = entry.first;
    module.definirNativo(name, [name](const auto &args) {
      ModuleUtils::quantidade(args, 1, 1, "cli.cor");
      return Value::fromString(ThemeManager::aplicar(
          color(name), ModuleUtils::texto(args, 0, "cli.cor")));
    });
  }
  module.definirNativo("loading", [](const auto &args) {
    ModuleUtils::quantidade(args, 1, 1, "cli.loading");
    return Value::fromNative(std::make_shared<CliLoading>(
        ModuleUtils::texto(args, 0, "cli.loading")));
  });
  module.definirNativo("progresso", [](const auto &args) {
    ModuleUtils::quantidade(args, 1, 1, "cli.progresso");
    return Value::fromNative(
        std::make_shared<CliProgress>(ModuleUtils::numero(args,

                                                          0, "cli.progresso")));
  });
  module.definirAliasNativo("progress", "progresso");
  module.definirNativo("tabela", [](const auto &args) {
    ModuleUtils::quantidade(args, 1, 1, "cli.tabela");
    if (args[0].tipo != ValueType::LISTA || !args[0].lista)
      throw cliArgumentError("cli.tabela exige lista de objetos.");
    const auto &rows = args[0].lista->valores;
    if (rows.size() > 1000)
      throw cliArgumentError("cli.tabela: limite de 1000 linhas.");
    std::vector<std::string> keys;
    for (const auto &row : rows) {
      if (row.tipo != ValueType::OBJECT || !row.objeto)
        throw cliArgumentError("cli.tabela exige objetos.");
      for (const auto &key : row.objeto->ordem())
        if (std::find(keys.begin(),

                      keys.end(), key) == keys.end())
          keys.push_back(key);
    }
    if (keys.empty())
      return Value::null();
    const auto width = std::max(4, (TerminalConsole::obterLargura() - 1) /
                                           static_cast<int>(keys.size()) -
                                       2);
    for (const auto &key : keys) {
      std::cout << cell(Value::fromString(key), width) << "  ";
    }
    std::cout << '\n';
    for (const auto &row : rows) {
      for (const auto &key : keys)
        std::cout << cell(row.objeto->existe(key) ? row.objeto->obter(key)
                                                  : Value::null(),

                          width)
                  << "  ";
      std::cout << '\n';
    }
    return Value::null();
  });
  module.definirAliasNativo("table", "tabela");
}
