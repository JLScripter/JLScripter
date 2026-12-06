#pragma once
#include "std/calc/core/calc_expression.hpp"
namespace Calc::Domain {
std::set<std::string> variables(const Tree &tree);
std::vector<std::string> descriptions(const Tree &tree);
void validate(const Tree &tree, const std::map<std::string, Value> &values,
              bool partial = false);
Tree source(const Value &expression);
} // namespace Calc::Domain
