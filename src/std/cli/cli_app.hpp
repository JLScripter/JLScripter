#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include "std/cli/cli_command.hpp"
#include "std/cli/cli_context.hpp"
#include "std/cli/cli_module.hpp"
#include "std/cli/cli_testing.hpp"

#include <map>
#include <string>
#include <vector>

class CliApp final : public NativeObject,
                     public std::enable_shared_from_this<CliApp> {
public:
  CliApp(std::string nome, CliModule::CallbackFactory callbackFactory);
  CliApp(const Value &config, CliModule::CallbackFactory callbackFactory);
  bool possuiMetodo(const std::string &nome) const override;
  Value executarMetodo(const std::string &nome,
                       const std::vector<Value> &argumentos) override;
  Value executeCommand(const std::vector<std::string> &arguments) {
    return executar(arguments);
  }

private:
  friend Value CliTesting::run(CliApp &, const Value &);
  std::shared_ptr<CliSessionState> session =
      std::make_shared<CliSessionState>();
  std::string mode = "once", prompt, historyFile;
  std::shared_ptr<const StyleMetadata> terminalStyle;
  std::vector<std::string> styleWarnings;
  Value interactive();
  Value setStyle(const std::vector<Value> &arguments);
  Value capabilities() const;
  std::string nomeApp;
  std::string versaoApp;
  std::string descricaoApp;
  CliModule::CallbackFactory callbackFactory;
  std::map<std::string, std::shared_ptr<CliCommandDefinition>> comandos;
  std::vector<std::string> ordemComandos;
  std::map<std::string, CliArgument> opcoes;
  std::vector<std::string> ordemOpcoes;

  Value executar(const std::vector<std::string> &arguments);
  void ajuda() const;
};
