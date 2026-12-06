#pragma once
#include "std/calc/core/calc_expression.hpp"
namespace Calc::Algebra {
Tree normalize(const Tree &tree);
Tree factor(const Tree &tree);
Tree collect(const Tree &tree, const std::string &variable);
bool equivalent(const Tree &left, const Tree &right);
Polynomial rationalRootFactors(Polynomial coefficients,
                               std::vector<Rational> &roots);
std::string pretty(const Tree &tree);
} // namespace Calc::Algebra
