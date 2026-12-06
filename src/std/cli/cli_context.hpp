#pragma once
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include <memory>
struct CliSessionState {
  bool stopped = false;
  int code = 0;
};
class CliContext final : public NativeObject {
  Value data;
  std::shared_ptr<CliSessionState> session;
  jls::cancellation::Signal signal;

public:
  CliContext(Value data, std::shared_ptr<CliSessionState> session,
             jls::cancellation::Signal signal);
  bool possuiPropriedade(const std::string &name) const override;
  Value obterPropriedade(const std::string &name) const override;
  bool possuiMetodo(const std::string &name) const override;
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override;
  int code = 0;
};
