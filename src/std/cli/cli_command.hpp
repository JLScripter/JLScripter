#pragma once
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include "std/cli/cli_module.hpp"
#include <memory>
#include <string>
#include <vector>

struct CliArgument {
  std::string name, type = "texto", description, alias;
  bool required = false, flag = false;
  Value fallback = Value::null();
  static CliArgument config(std::string name, const Value &options,
                            bool flag = false);
  Value convert(const std::string &text) const;
};
class CliCommandDefinition final
    : public NativeObject,
      public std::enable_shared_from_this<CliCommandDefinition> {
  CliModule::CallbackFactory factory;

public:
  std::string name, description;
  std::vector<std::string> aliases;
  std::vector<CliArgument> positional, options;
  CliModule::Callback handler;
  std::function<Value(const std::vector<Value> &)> registerChild;
  bool legacy = false;
  bool acceptsContext = true;
  CliCommandDefinition(std::string name, std::string description,
                       CliModule::CallbackFactory factory);
  bool possuiMetodo(const std::string &name) const override;
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override;
};
