#pragma once
#include "std/calc/core/calc_expression.hpp"
namespace Calc::Resources {
struct Limits {
  unsigned integerBits = 16384, tokens = 4096, depth = 128, evaluations = 8192,
           cacheEntries = 32;
};
const Limits &limits();
Tree cached(const std::string &source);
void remember(const std::string &source, const Tree &tree, unsigned nodes);
Value configure(const Value *options);
Value clearCache();
} // namespace Calc::Resources
