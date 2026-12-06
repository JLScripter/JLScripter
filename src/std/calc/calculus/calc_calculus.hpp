#pragma once
#include "std/calc/core/calc_expression.hpp"
namespace Calc::Calculus {
Tree integrate(const Tree &tree, const std::string &variable,
               unsigned depth = 0);
Value limit(const Tree &tree, const std::string &variable, const Value &point,
            const Value *options = nullptr);
} // namespace Calc::Calculus
