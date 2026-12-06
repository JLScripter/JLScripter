#pragma once
#include "runtime/core/value.hpp"
#include <functional>
#include <vector>
namespace Calc::Numerical {
struct Search {
  double point, value;
  unsigned iterations;
};
Search bisect(const std::function<double(double)> &function, double low,
              double high, double xTolerance = 1e-10, double fTolerance = 1e-10,
              unsigned iterations = 512);
Value root(const Value &expression, const Value &variable,
           const Value &options);
Value optimize(const Value &expression, const Value &variable,
               const Value &options, bool maximum);
Value integrate(const std::vector<Value> &arguments);
} // namespace Calc::Numerical
