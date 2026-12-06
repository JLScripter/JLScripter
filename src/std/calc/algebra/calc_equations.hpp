#pragma once
#include "std/calc/core/calc_expression.hpp"
namespace Calc::Equations {
Value solve(const Tree &tree, const Value *options = nullptr);
}
