#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include "std/thread/thread_module.hpp"

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

class ThreadTask final : public NativeObject {
public:
  explicit ThreadTask(ThreadModule::IsolatedCallback callback);
  ~ThreadTask() override;

  bool possuiPropriedade(const std::string &nome) const override;
  Value obterPropriedade(const std::string &nome) const override;
  bool possuiMetodo(const std::string &nome) const override;
  Value executarMetodo(const std::string &nome,
                       const std::vector<Value> &argumentos) override;

  void iniciar();
  Value esperar();
  Value esperarPor(long long timeoutMs);

private:
  struct State;
  std::shared_ptr<State> state;
  void iniciarInterno(bool reject);
  Value waitResult(long long timeout);
};
