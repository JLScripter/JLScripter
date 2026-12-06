#pragma once
#include "runtime/core/value.hpp"
#include <vector>
namespace Calc::Probability {
double normalCDF(double z);
double normalQuantile(double probability);
Value binomial(const std::vector<Value> &arguments, bool cumulative = false);
Value poisson(const std::vector<Value> &arguments, bool cumulative = false);
Value exponential(const std::vector<Value> &arguments, bool cumulative);
Value uniform(const std::vector<Value> &arguments, bool cumulative);
Value sampleNormal(const std::vector<Value> &arguments);
} // namespace Calc::Probability
