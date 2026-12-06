#include "std/thread/thread_task.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/common/module_utils.hpp"
#include "std/thread/thread_executor.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>

struct ThreadTask::State {
  explicit State(ThreadModule::IsolatedCallback cb) : callback(std::move(cb)) {}
  ThreadModule::IsolatedCallback callback;
  std::mutex mutex;
  std::condition_variable ready;
  bool started = false, finished = false, cancelled = false;
  jls::cancellation::Signal cancel = std::make_shared<std::atomic<bool>>(false);
  Value value;
  std::exception_ptr error;
};
namespace {
long long duration(const std::vector<Value> &args) {
  if (args.empty())
    return -1;
  const auto value = TimeRuntime::extrairDuracao(args[0], "thread.wait");
  const auto maximum = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::duration::max())
                           .count() /
                       2;
  if (value < 0 || value > maximum ||
      (args[0].tipo == ValueType::NUMBER &&
       std::floor(args[0].numero) != args[0].numero))
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "ThreadTimeoutError: timeout deve ser inteiro nao "
                         "negativo dentro do limite do relogio.",
                         "thread.wait");
  return value;
}
} // namespace
ThreadTask::ThreadTask(ThreadModule::IsolatedCallback callback)
    : NativeObject("thread.tarefa"),
      state(std::make_shared<State>(std::move(callback))) {
  if (!state->callback)
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "Callback invalido.",
                         "thread.create");
}
ThreadTask::~ThreadTask() {
  // The callback still borrows its parent's AST. Drain it before releasing the
  // parent's scopes; cooperative cancellation interrupts JLS loops and waits.
  std::unique_lock<std::mutex> lock(state->mutex);
  if (state->started && !state->finished) {
    // Preserve normal short callbacks during scope/closure teardown. Cancel
    // only after a bounded grace period, rather than discarding valid work.
    if (!state->ready.wait_for(lock, std::chrono::seconds(1),
                               [&] { return state->finished; })) {
      std::fputs("thread: solicitando cancelamento de tarefa pendente.\n",
                 stderr);
      state->cancel->store(true);
      if (!state->ready.wait_for(lock, std::chrono::seconds(1),
                                 [&] { return state->finished; })) {
        std::fputs("thread: aguardando operacao nativa nao cooperativa antes "
                   "de liberar o interpretador.\n",
                   stderr);
        state->ready.wait(lock, [&] { return state->finished; });
      }
    }
  }
}
void ThreadTask::iniciarInterno(bool reject) {
  auto shared = state;
  {
    std::lock_guard<std::mutex> lock(shared->mutex);
    if (shared->started || shared->finished) {
      if (reject)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "ThreadStateError: tarefa iniciada ou cancelada.",
                             "thread.start");
      return;
    }
    shared->started = true;
  }
  try {
    jls::threads::submit([shared] {
      auto callback = std::move(shared->callback);
      Value result;
      std::exception_ptr failure;
      bool cancelled = false;
      {
        jls::cancellation::Scope scope(shared->cancel);
        try {
          jls::cancellation::check();
          result = callback({});
          jls::cancellation::check();
        } catch (const jls::cancellation::Cancelled &) {
          cancelled = true;
        } catch (...) {
          failure = std::current_exception();
        }
      }
      {
        std::lock_guard<std::mutex> lock(shared->mutex);
        shared->value = std::move(result);
        shared->error = failure;
        shared->cancelled = cancelled;
        shared->finished = true;
      }
      shared->ready.notify_all();
    });
  } catch (...) {
    std::lock_guard<std::mutex> lock(shared->mutex);
    shared->error = std::current_exception();
    shared->finished = true;
    shared->ready.notify_all();
    throw;
  }
}
void ThreadTask::iniciar() { iniciarInterno(true); }
Value ThreadTask::waitResult(long long timeout) {
  iniciarInterno(false);
  std::unique_lock<std::mutex> lock(state->mutex);
  const auto deadline = timeout < 0
                            ? std::chrono::steady_clock::time_point::max()
                            : std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(timeout);
  while (!state->finished) {
    jls::cancellation::check();
    if (std::chrono::steady_clock::now() >= deadline)
      break;
    state->ready.wait_until(
        lock, std::min(deadline, std::chrono::steady_clock::now() +
                                     std::chrono::milliseconds(20)));
  }
  auto object = std::make_shared<Object>();
  auto put = [&](const char *pt, const char *en, Value value) {
    object->definir(pt, value);
    object->definir(en, value);
  };
  put("finalizado", "finished", Value::fromBoolean(state->finished));
  put("concluido", "completed",
      Value::fromBoolean(state->finished && !state->error &&
                         !state->cancelled));
  put("timeout", "timeout", Value::fromBoolean(!state->finished));
  put("cancelado", "cancelled", Value::fromBoolean(state->cancelled));
  put("falhou", "failed", Value::fromBoolean(bool(state->error)));
  put("valor", "value",
      state->value.tipo == ValueType::VOID ? Value{} : state->value);
  Value error;
  if (state->cancelled)
    error = Value::fromString("ThreadCancelledError");
  else if (state->error) {
    try {
      std::rethrow_exception(state->error);
    } catch (const std::exception &e) {
      error = Value::fromString(e.what());
    } catch (...) {
      error = Value::fromString("ThreadError: falha nao padrao no callback.");
    }
  }
  put("erro", "error", error);
  return Value::fromOwnedObject(object);
}
Value ThreadTask::esperar() { return esperarPor(-1); }
Value ThreadTask::esperarPor(long long timeout) {
  const auto maximum = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::duration::max())
                           .count() /
                       2;
  if (timeout > maximum)
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "Timeout excede limite do relogio.", "thread.wait");
  if (timeout < -1)
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "Timeout invalido.",
                         "thread.wait");
  auto result = waitResult(timeout);
  if (result.objeto->obter("timeout").booleano)
    return Value::fromBoolean(false);
  std::lock_guard<std::mutex> lock(state->mutex);
  if (state->cancelled)
    throw jls::cancellation::Cancelled();
  if (state->error)
    std::rethrow_exception(state->error);
  return state->value;
}
bool ThreadTask::possuiPropriedade(const std::string &name) const {
  return name == "ativa" || name == "active" || name == "finalizada" ||
         name == "finished" || name == "cancelada" || name == "cancelled" ||
         name == "cancelamentoSolicitado" || name == "cancellationRequested";
}
Value ThreadTask::obterPropriedade(const std::string &name) const {
  std::lock_guard<std::mutex> lock(state->mutex);
  if (name == "ativa" || name == "active")
    return Value::fromBoolean(state->started && !state->finished);
  if (name == "finalizada" || name == "finished")
    return Value::fromBoolean(state->finished);
  if (name == "cancelada" || name == "cancelled")
    return Value::fromBoolean(state->cancelled);
  if (name == "cancelamentoSolicitado" || name == "cancellationRequested")
    return Value::fromBoolean(state->cancel->load());
  return NativeObject::obterPropriedade(name);
}
bool ThreadTask::possuiMetodo(const std::string &name) const {
  return name == "iniciar" || name == "start" || name == "esperar" ||
         name == "wait" || name == "esperarResultado" || name == "waitResult" ||
         name == "cancelar" || name == "cancel";
}
Value ThreadTask::executarMetodo(const std::string &name,
                                 const std::vector<Value> &args) {
  if (name == "iniciar" || name == "start") {
    ModuleUtils::quantidade(args, 0, 0, "thread.start");
    iniciar();
    return Value{};
  }
  if (name == "esperar" || name == "wait" || name == "esperarResultado" ||
      name == "waitResult") {
    ModuleUtils::quantidade(args, 0, 1, "thread.wait");
    const auto timeout = duration(args);
    return name == "esperarResultado" || name == "waitResult"
               ? waitResult(timeout)
               : esperarPor(timeout);
  }
  if (name == "cancelar" || name == "cancel") {
    ModuleUtils::quantidade(args, 0, 0, "thread.cancel");
    std::lock_guard<std::mutex> lock(state->mutex);
    if (state->finished)
      return Value::fromBoolean(false);
    state->cancel->store(true);
    if (!state->started) {
      state->cancelled = true;
      state->finished = true;
      state->callback = {};
    }
    state->ready.notify_all();
    return Value::fromBoolean(true);
  }
  return NativeObject::executarMetodo(name, args);
}
