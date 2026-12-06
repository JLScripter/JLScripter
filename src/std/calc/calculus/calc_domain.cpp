#include "std/calc/calculus/calc_domain.hpp"
#include <algorithm>
#include <cmath>

namespace Calc::Domain {
namespace {
enum class Rule { Nonzero, Positive, Nonnegative, UnitInterval };
struct Constraint {
  Tree value;
  Rule rule;
};
void constraints(const Tree &tree, std::vector<Constraint> &out,
                 unsigned depth = 0) {
  if (depth > 128 || out.size() > 8192)
    fail("Dominio excede limite estrutural.", JLErrorCode::CALC_RESOURCE);
  if (tree->kind == Node::Kind::Binary && tree->value == "/")
    out.push_back({tree->children[1], Rule::Nonzero});
  if (tree->kind == Node::Kind::Call) {
    const auto &name = tree->value;
    if (name == "ln" || name == "log")
      out.push_back({tree->children[0], Rule::Positive});
    if (name == "sqrt" || name == "raiz")
      out.push_back({tree->children[0], Rule::Nonnegative});
    if (name == "asin" || name == "aseno" || name == "acos" ||
        name == "acosseno")
      out.push_back({tree->children[0], Rule::UnitInterval});
  }
  for (auto &child : tree->children)
    constraints(child, out, depth + 1);
}
int sign(const Value &value) {
  if (auto n = std::dynamic_pointer_cast<Number>(value.nativo); n && n->isExact)
    return n->exact.zero() ? 0 : n->exact.numerator.negative() ? -1 : 1;
  const auto v = real(value);
  return v < 0 ? -1 : v > 0 ? 1 : 0;
}
} // namespace
std::set<std::string> variables(const Tree &tree) {
  std::vector<Constraint> list;
  constraints(tree, list);
  std::set<std::string> out;
  for (auto &c : list) {
    auto v = Calc::variables(c.value);
    out.insert(v.begin(), v.end());
  }
  return out;
}
std::vector<std::string> descriptions(const Tree &tree) {
  std::vector<Constraint> list;
  constraints(tree, list);
  std::vector<std::string> out;
  for (auto &c : list) {
    auto text =
        render(c.value) + (c.rule == Rule::Nonzero       ? " != 0"
                           : c.rule == Rule::Positive    ? " > 0"
                           : c.rule == Rule::Nonnegative ? " >= 0"
                                                         : " in [-1,1]");
    if (std::find(out.begin(), out.end(), text) == out.end())
      out.push_back(text);
  }
  return out;
}
void validate(const Tree &tree, const std::map<std::string, Value> &values,
              bool partial) {
  std::vector<Constraint> list;
  constraints(tree, list);
  for (auto &c : list) {
    const auto needed = Calc::variables(c.value);
    if (partial &&
        std::any_of(needed.begin(), needed.end(), [&](const std::string &name) {
          return !values.count(name);
        }))
      continue;
    const auto value = evaluate(c.value, values);
    bool valid = true;
    if (c.rule == Rule::Nonzero) {
      if (auto n = std::dynamic_pointer_cast<Number>(value.nativo);
          n && n->isExact)
        valid = !n->exact.zero();
      else
        valid = complex(value) != std::complex<double>();
    } else if (c.rule == Rule::Positive)
      valid = sign(value) > 0;
    else if (c.rule == Rule::Nonnegative)
      valid = sign(value) >= 0;
    else {
      const auto n = real(value);
      valid = n >= -1 && n <= 1;
    }
    if (!valid)
      fail("Valor fora do dominio preservado da expressao original: " +
               render(c.value),
           JLErrorCode::CALC_DOMAIN);
  }
}
Tree source(const Value &value) {
  if (auto e = std::dynamic_pointer_cast<Expression>(value.nativo))
    return e->originalDomain ? e->originalDomain : e->tree;
  return expression(value);
}
} // namespace Calc::Domain
