#pragma once
#include "runtime/core/value.hpp"
#include <vector>
namespace Calc::Linear {
Value solve(const Value &matrix, const Value &right);
Value rank(const Value &matrix);
Value determinant(const Value &matrix);
Value inverse(const Value &matrix);
Value lu(const Value &matrix);
Value qr(const Value &matrix);
Value cholesky(const Value &matrix);
Value multiply(const Value &left, const Value &right);
Value transpose(const Value &matrix);
Value norm(const Value &matrix);
std::vector<double> leastSquares(const std::vector<std::vector<double>> &matrix,
                                 const std::vector<double> &right);
} // namespace Calc::Linear
