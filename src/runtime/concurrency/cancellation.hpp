#pragma once
#include "diagnostics/runtime_error.hpp"
#include <atomic>
#include <chrono>
#include <memory>

namespace jls::cancellation {
using Signal = std::shared_ptr<std::atomic<bool>>;
class Cancelled final : public JLRuntimeError {
public:
  Cancelled()
      : JLRuntimeError(
            JLErrorCode::ARGUMENT,
            "ThreadCancelledError: tarefa cancelada cooperativamente.",
            "thread") {
    category = "cancelled";
  }
};
struct Scope {
  Signal signal;
  Scope *previous;
  std::chrono::steady_clock::time_point deadline =
      std::chrono::steady_clock::time_point::max();
  inline static thread_local Scope *current = nullptr;
  explicit Scope(Signal value) : signal(std::move(value)), previous(current) {
    current = this;
  }
  explicit Scope(std::chrono::milliseconds duration)
      : signal(std::make_shared<std::atomic<bool>>(false)), previous(current),
        deadline(std::chrono::steady_clock::now() + duration) {
    current = this;
  }
  ~Scope() { current = previous; }
  Scope(const Scope &) = delete;
  Scope &operator=(const Scope &) = delete;
};
inline bool requested() {
  for (auto *scope = Scope::current; scope; scope = scope->previous)
    if (scope->signal->load())
      return true;
  return false;
}
inline void check() {
  if (requested())
    throw Cancelled();
  for (auto *scope = Scope::current; scope; scope = scope->previous)
    if (std::chrono::steady_clock::now() >= scope->deadline) {
      JLRuntimeError error(JLErrorCode::ARGUMENT,
                           "TestTimeoutError: tempo limite do teste excedido.",
                           "test");
      error.category = "timeout";
      throw error;
    }
}
} // namespace jls::cancellation
