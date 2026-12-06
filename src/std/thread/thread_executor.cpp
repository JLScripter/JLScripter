#include "std/thread/thread_executor.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
namespace jls::threads {
namespace {
thread_local unsigned workerDepth = 0;
std::size_t setting(const char *key, std::size_t initial, std::size_t maximum) {
  const char *text = std::getenv(key);
  if (!text || !*text)
    return initial;
  const std::string value = text;
  std::size_t number = 0;
  const auto parsed =
      std::from_chars(value.data(), value.data() + value.size(), number);
  if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
      number < 1 || number > maximum)
    throw JLRuntimeError(
        JLErrorCode::ARGUMENT,
        std::string("ThreadConfigError: limite invalido em ") + key, "thread");
  return number;
}
struct Pool {
  const std::size_t count = setting(
      "JLS_MAX_THREADS",
      std::min(8U, std::max(2U, std::thread::hardware_concurrency())), 64);
  const std::size_t maximum = setting("JLS_THREAD_QUEUE_LIMIT", 1024, 8192);
  std::mutex mutex;
  std::condition_variable ready;
  std::deque<std::function<void()>> jobs;
  bool stopping = false;
  std::vector<std::thread> workers;
  Pool() {
    try {
      for (std::size_t i = 0; i < count; ++i)
        workers.emplace_back([this] {
          workerDepth = 1;
          for (;;) {
            std::function<void()> job;
            {
              std::unique_lock<std::mutex> lock(mutex);
              ready.wait(lock, [&] { return stopping || !jobs.empty(); });
              if (stopping && jobs.empty())
                return;
              job = std::move(jobs.front());
              jobs.pop_front();
            }
            job();
          }
        });
    } catch (...) {
      stop();
      throw;
    }
  }
  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      stopping = true;
    }
    ready.notify_all();
    for (auto &thread : workers)
      if (thread.joinable())
        thread.join();
  }
  ~Pool() { stop(); }
};
Pool &pool() {
  static Pool result;
  return result;
}
} // namespace
std::size_t concurrency() { return pool().count; }
std::size_t queueLimit() { return pool().maximum; }
void submit(std::function<void()> job) {
  // Nested waits on a saturated pool execute their child inline, without
  // spawning extra threads or waiting for another occupied worker.
  if (workerDepth) {
    if (workerDepth >= 16)
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "ThreadLimitError: tarefas aninhadas excedem 16 niveis.", "thread");
    ++workerDepth;
    try {
      job();
    } catch (...) {
      --workerDepth;
      throw;
    }
    --workerDepth;
    return;
  }
  auto &executor = pool();
  {
    std::lock_guard<std::mutex> lock(executor.mutex);
    if (executor.stopping || executor.jobs.size() >= executor.maximum)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ThreadLimitError: fila de tarefas cheia.",
                           "thread");
    executor.jobs.push_back(std::move(job));
  }
  executor.ready.notify_one();
}
} // namespace jls::threads
