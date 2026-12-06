#pragma once
#include "runtime/core/value.hpp"
namespace Calc::Statistics {
Value percentile(const Value &data, const Value &percent);
Value quartiles(const Value &data);
Value polynomialRegression(const Value &x, const Value &y, const Value &degree);
Value confidence(const Value &data, const Value &sigma,
                 const Value *level = nullptr);
} // namespace Calc::Statistics
