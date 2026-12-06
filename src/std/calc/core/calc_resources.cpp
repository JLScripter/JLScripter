#include "std/calc/core/calc_resources.hpp"
#include "runtime/core/object.hpp"
#include <cmath>
#include <list>

namespace Calc::Resources {
namespace {
struct Entry {
  std::string source;
  Tree tree;
  unsigned nodes;
};
struct State {
  Limits limits;
  std::list<Entry> cache;
  std::size_t bytes = 0, nodes = 0, hits = 0, misses = 0;
};
thread_local State state;
void eraseOldest() {
  state.bytes -= state.cache.back().source.size();
  state.nodes -= state.cache.back().nodes;
  state.cache.pop_back();
}
Value info() {
  auto out = std::make_shared<Object>();
  for (auto [name, value] : {std::pair{"integerBits", state.limits.integerBits},
                             {"tokens", state.limits.tokens},
                             {"depth", state.limits.depth},
                             {"evaluations", state.limits.evaluations},
                             {"cacheEntries", state.limits.cacheEntries}})
    out->definir(name, Value::fromNumber(value));
  out->definir("cached", Value::fromNumber(state.cache.size()));
  out->definir("hits", Value::fromNumber(state.hits));
  out->definir("misses", Value::fromNumber(state.misses));
  return Value::fromOwnedObject(std::move(out));
}
} // namespace
const Limits &limits() { return state.limits; }
Tree cached(const std::string &source) {
  for (auto i = state.cache.begin(); i != state.cache.end(); ++i)
    if (i->source == source) {
      auto tree = i->tree;
      state.cache.splice(state.cache.begin(), state.cache, i);
      ++state.hits;
      return tree;
    }
  ++state.misses;
  return {};
}
void remember(const std::string &source, const Tree &tree, unsigned nodes) {
  if (!state.limits.cacheEntries)
    return;
  while (!state.cache.empty() &&
         (state.cache.size() >= state.limits.cacheEntries ||
          state.bytes + source.size() > 131072 || state.nodes + nodes > 16384))
    eraseOldest();
  if (source.size() > 131072 || nodes > 16384)
    return;
  state.cache.push_front({source, tree, nodes});
  state.bytes += source.size();
  state.nodes += nodes;
}
Value clearCache() {
  state.cache.clear();
  state.bytes = state.nodes = state.hits = state.misses = 0;
  return info();
}
Value configure(const Value *options) {
  if (!options)
    return info();
  if (options->tipo != ValueType::OBJECT || !options->objeto)
    fail("Configuracao Calc exige objeto.", JLErrorCode::CALC_TYPE);
  auto next = state.limits;
  for (auto &[name, value] : options->objeto->itens()) {
    const auto n = real(value);
    unsigned *field = nullptr, maximum = 0, minimum = 1;
    if (name == "integerBits") {
      field = &next.integerBits;
      maximum = 16384;
      minimum = 64;
    } else if (name == "tokens") {
      field = &next.tokens;
      maximum = 4096;
    } else if (name == "depth") {
      field = &next.depth;
      maximum = 128;
    } else if (name == "evaluations") {
      field = &next.evaluations;
      maximum = 8192;
    } else if (name == "cacheEntries") {
      field = &next.cacheEntries;
      maximum = 64;
      minimum = 0;
    } else
      fail("Configuracao Calc desconhecida: " + name, JLErrorCode::CALC_TYPE);
    if (n < minimum || n > maximum || n != std::floor(n))
      fail("Limite Calc fora da faixa: " + name, JLErrorCode::CALC_DOMAIN);
    *field = static_cast<unsigned>(n);
  }
  state.limits = next;
  return clearCache();
}
} // namespace Calc::Resources
