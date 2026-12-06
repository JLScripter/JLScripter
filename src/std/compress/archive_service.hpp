#pragma once
#include "runtime/core/value.hpp"
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace jls::compression {
using Bytes = std::vector<std::uint8_t>;
struct Limits {
  std::size_t input = 64U * 1024 * 1024, entries = 10000,
              total = 256U * 1024 * 1024, file = 64U * 1024 * 1024, depth = 32,
              ratio = 1000, milliseconds = 30000;
  bool overwrite = false;
};
Limits options(const Value &value);
class Budget {
  Limits limits;
  std::chrono::steady_clock::time_point start =
      std::chrono::steady_clock::now();
  std::size_t inputSize, total = 0;

public:
  Budget(const Limits &settings, std::size_t input)
      : limits(settings), inputSize(input) {}
  void check() const;
  void add(std::size_t count);
};
[[noreturn]] void fail(const std::string &message);
Bytes gzip(const Bytes &data, const Limits &limits);
Bytes gunzip(const Bytes &data, const Limits &limits);
void create(const std::string &source, const std::string &destination,
            const Limits &limits);
std::vector<std::string> read(const std::string &source,
                              const std::string *destination,
                              const Limits &limits);
std::string gzipFile(const std::string &source, const std::string &destination,
                     bool decompress, const Limits &limits);
} // namespace jls::compression
