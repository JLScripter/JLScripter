#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/files/file_service.hpp"
#include "std/database/sql_integer.hpp"
#include "std/log/log_module.hpp"
#include "std/log/log_safety.hpp"
#include "std/thread/thread_executor.hpp"
#include "std/thread/thread_task.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
namespace fs = std::filesystem;
namespace {
int checks = 0;
void check(bool result, const char *text) {
  if (!result)
    throw std::runtime_error(text);
  ++checks;
}
template <class F> void denied(F action) {
  try {
    action();
  } catch (const JLRuntimeError &) {
    ++checks;
    return;
  }
  throw std::runtime_error("Expected typed error");
}
Value str(const std::string &text) { return Value::fromString(text); }
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() /
      fs::u8path(
          "jls-part78-native-" +
          std::to_string(
              std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directory(root);
  try {
    auto no = std::make_shared<ThreadTask>(
        [](const std::vector<Value> &) { return Value::fromBoolean(false); });
    auto report = no->executarMetodo("waitResult", {});
    check(report.objeto->obter("completed").booleano &&
              !report.objeto->obter("value").booleano,
          "False result confused with timeout");
    auto nothing = std::make_shared<ThreadTask>(
        [](const std::vector<Value> &) { return Value{}; });
    check(nothing->executarMetodo("waitResult", {})
              .objeto->obter("completed")
              .booleano,
          "Null result not completed");
    auto slow = std::make_shared<ThreadTask>([](const std::vector<Value> &) {
      std::this_thread::sleep_for(std::chrono::milliseconds(35));
      return Value::fromNumber(7);
    });
    check(slow->executarMetodo("waitResult", {Value::fromNumber(0)})
              .objeto->obter("timeout")
              .booleano,
          "Timeout not reported");
    check(slow->esperar().numero == 7, "Result after timeout");
    auto bad =
        std::make_shared<ThreadTask>([](const std::vector<Value> &) -> Value {
          throw JLRuntimeError(JLErrorCode::TYPE, "SYNTHETIC failure",
                               "native");
        });
    check(
        bad->executarMetodo("waitResult", {}).objeto->obter("failed").booleano,
        "Failure state missing");
    denied([&] { bad->esperar(); });
    auto cancel = std::make_shared<ThreadTask>([](const std::vector<Value> &) {
      for (;;) {
        jls::cancellation::check();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return Value{};
    });
    cancel->iniciar();
    cancel->executarMetodo("cancel", {});
    check(cancel->executarMetodo("waitResult", {Value::fromNumber(1000)})
              .objeto->obter("cancelled")
              .booleano,
          "Cancellation not acknowledged");
    denied([&] { no->esperarPor(std::numeric_limits<long long>::max()); });
    std::atomic<int> active{0}, peak{0};
    std::vector<std::shared_ptr<ThreadTask>> tasks;
    for (int i = 0; i < 80; ++i) {
      auto t = std::make_shared<ThreadTask>([&](const std::vector<Value> &) {
        const int count = ++active;
        int previous = peak.load();
        while (count > previous &&
               !peak.compare_exchange_weak(previous, count)) {
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        --active;
        return Value::fromNumber(1);
      });
      t->iniciar();
      tasks.push_back(t);
    }
    for (const auto &t : tasks)
      check(t->esperar().numero == 1, "Many-task result mismatch");
    check(peak.load() <= static_cast<int>(jls::threads::concurrency()),
          "Pool concurrency exceeded");
    auto parent = std::make_shared<ThreadTask>([](const std::vector<Value> &) {
      ThreadTask child(
          [](const std::vector<Value> &) { return Value::fromNumber(8); });
      return child.esperar();
    });
    check(parent->esperar().numero == 8, "Nested pool wait deadlocked");
    auto shared = std::make_shared<ThreadTask>([](const std::vector<Value> &) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      return Value::fromNumber(12);
    });
    std::atomic<int> good{0};
    std::vector<std::thread> waiters;
    for (int i = 0; i < 8; ++i)
      waiters.emplace_back([&] {
        if (shared->esperar().numero == 12)
          ++good;
      });
    for (auto &t : waiters)
      t.join();
    check(good.load() == 8, "Concurrent waiters raced");
    for (const auto *value :
         {"2147483647", "2147483648", "9007199254740991", "9007199254740992",
          "9223372036854775807", "-9223372036854775808"}) {
      const auto raw = SqlInteger::parse(str(value));
      SqlInteger integer(raw);
      check(integer.representar() == value, "SQL int64 precision lost");
      check(integer.executarMetodo("equals", {str(value)}).booleano,
            "SQL int64 comparison failed");
    }
    denied([&] { SqlInteger::parse(str("9223372036854775808")); });
    denied([&] {
      SqlInteger(9223372036854775807LL).executarMetodo("toNumber", {});
    });
    std::unique_ptr<Module> log(LogModule::criar());
    const auto file = (root / fs::u8path("real.log")).u8string();
    log->executarNativo("file", std::vector<Value>{str(file)});
    log->executarNativo("format", std::vector<Value>{str("json")});
    std::vector<std::thread> writers;
    for (int i = 0; i < 6; ++i)
      writers.emplace_back([&] {
        for (int j = 0; j < 20; ++j)
          log->executarNativo("info",
                              std::vector<Value>{str("concurrent event")});
      });
    writers.emplace_back([&] {
      for (int i = 0; i < 100; ++i)
        log->executarNativo("level",
                            std::vector<Value>{str(i % 2 ? "debug" : "info")});
    });
    for (auto &thread : writers)
      thread.join();
    std::ifstream input(fs::u8path(file));
    std::string line;
    unsigned count = 0;
    while (std::getline(input, line)) {
      check(line.front() == '{' && line.back() == '}',
            "Concurrent log record split");
      ++count;
    }
    input.close();
    check(count == 120, "Concurrent log records lost");
    const auto redacted = jls::logging::redact(
        "Authorization: Bearer "
        "SYNTHETIC\npostgresql://name:SECRET@host/db?api_key=PRIVATE");
    check(redacted.find("SYNTHETIC") == std::string::npos &&
              redacted.find("SECRET") == std::string::npos &&
              redacted.find("PRIVATE") == std::string::npos,
          "Text secret redaction failed");
    std::cout << checks
              << " native checks passed: bounded workers, concurrent "
                 "waiters/logging, exact int64, cancellation.\n";
    fs::remove_all(root);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    std::error_code ec;
    fs::remove_all(root, ec);
    return 1;
  }
}
