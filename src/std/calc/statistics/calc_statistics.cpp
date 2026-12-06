#include "std/calc/statistics/calc_statistics.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/core/calc_number.hpp"
#include "std/calc/linear_algebra/calc_linear.hpp"
#include "std/calc/probability/calc_probability.hpp"
#include <algorithm>
#include <cmath>

namespace Calc::Statistics {
namespace {
std::vector<double> data(const Value &v) {
  if (v.tipo != ValueType::LISTA || !v.lista || v.lista->valores.empty() ||
      v.lista->valores.size() > 1000000)
    fail("Dados estatisticos exigem 1 a 10^6 valores reais finitos.",
         JLErrorCode::CALC_TYPE);
  std::vector<double> out;
  out.reserve(v.lista->valores.size());
  for (auto &x : v.lista->valores)
    out.push_back(real(x));
  return out;
}
double quantile(const std::vector<double> &sorted, double p) {
  const auto h = (sorted.size() - 1) * p, index = std::floor(h),
             weight = h - index;
  const auto i = static_cast<std::size_t>(index);
  if (i + 1 >= sorted.size())
    return sorted.back();
  return finite((1 - weight) * sorted[i] + weight * sorted[i + 1]).numero;
}
} // namespace
Value percentile(const Value &values, const Value &percent) {
  auto p = real(percent);
  if (p < 0 || p > 100)
    fail("Percentil deve pertencer a [0,100].", JLErrorCode::CALC_DOMAIN);
  auto sorted = data(values);
  std::sort(sorted.begin(), sorted.end());
  return finite(quantile(sorted, p / 100));
}
Value quartiles(const Value &values) {
  auto sorted = data(values);
  std::sort(sorted.begin(), sorted.end());
  auto out = std::make_shared<Object>();
  auto a = quantile(sorted, 0.25), b = quantile(sorted, 0.5),
       c = quantile(sorted, 0.75);
  out->definir("q1", finite(a));
  out->definir("median", finite(b));
  out->definir("q3", finite(c));
  out->definir("iqr",
               finite(static_cast<double>(static_cast<long double>(c) - a)));
  out->definir("method", Value::fromString("Hyndman-Fan type 7"));
  out->definir("exact", Value::fromBoolean(false));
  return Value::fromOwnedObject(std::move(out));
}
Value polynomialRegression(const Value &x, const Value &y,
                           const Value &degree) {
  auto xs = data(x), ys = data(y);
  const auto n = real(degree);
  if (n < 0 || n > 12 || n != std::floor(n) || xs.size() != ys.size() ||
      xs.size() > 128 || xs.size() <= n)
    fail("Regressao polinomial exige grau inteiro 0..12, 1..128 pares e "
         "amostras > grau.",
         JLErrorCode::CALC_DOMAIN);
  const auto count = xs.size();
  long double center = 0;
  for (auto v : xs)
    center += static_cast<long double>(v) / count;
  long double scale = 0;
  for (auto v : xs)
    scale = std::max(scale, std::abs(static_cast<long double>(v) - center));
  if (scale == 0 && n > 0)
    fail("X constante nao define regressao de grau positivo.",
         JLErrorCode::CALC_DOMAIN);
  if (scale == 0)
    scale = 1;
  const auto c = finite(static_cast<double>(center)).numero,
             s = finite(static_cast<double>(scale)).numero;
  std::vector<std::vector<double>> design(
      count, std::vector<double>(static_cast<unsigned>(n) + 1));
  for (std::size_t i = 0; i < count; ++i) {
    const auto z =
        static_cast<double>((static_cast<long double>(xs[i]) - center) / scale);
    double power = 1;
    for (auto &value : design[i]) {
      value = power;
      power *= z;
    }
  }
  const auto coefficients = Linear::leastSquares(design, ys);
  long double mean = 0;
  for (auto v : ys)
    mean += static_cast<long double>(v) / count;
  long double residual = 0, total = 0;
  for (std::size_t i = 0; i < count; ++i) {
    long double predicted = 0;
    for (std::size_t j = 0; j < coefficients.size(); ++j)
      predicted += static_cast<long double>(design[i][j]) * coefficients[j];
    residual += (predicted - ys[i]) * (predicted - ys[i]);
    total += (static_cast<long double>(ys[i]) - mean) * (ys[i] - mean);
  }
  auto result = std::make_shared<Object>();
  auto list = std::make_shared<List>();
  for (auto v : coefficients)
    list->adicionar(finite(v));
  result->definir("coefficients", Value::fromOwnedLista(std::move(list)));
  result->definir("center", finite(c));
  result->definir("scale", finite(s));
  result->definir("basis", Value::fromString(
                               "((x-center)/scale)^k; ascending coefficients"));
  result->definir("rSquared", finite(total == 0 ? (residual < 1e-20 ? 1 : 0)
                                                : static_cast<double>(
                                                      1 - residual / total)));
  result->definir("residualSumSquares", finite(static_cast<double>(residual)));
  result->definir("exact", Value::fromBoolean(false));
  result->definir("method",
                  Value::fromString("centered_scaled_householder_qr"));
  return Value::fromOwnedObject(std::move(result));
}
Value confidence(const Value &values, const Value &deviation,
                 const Value *level) {
  auto xs = data(values);
  const auto sigma = real(deviation), p = level ? real(*level) : 0.95;
  if (sigma <= 0 || p <= 0 || p >= 1)
    fail("Desvio populacional conhecido deve ser positivo; confianca em (0,1).",
         JLErrorCode::CALC_DOMAIN);
  long double mean = 0;
  for (auto x : xs)
    mean += static_cast<long double>(x) / xs.size();
  const auto width = -Probability::normalQuantile((1 - p) / 2) * sigma /
                     std::sqrt(static_cast<double>(xs.size()));
  auto out = std::make_shared<Object>();
  out->definir("lower", finite(static_cast<double>(mean - width)));
  out->definir("upper", finite(static_cast<double>(mean + width)));
  out->definir("confidence", finite(p));
  out->definir("exact", Value::fromBoolean(false));
  out->definir(
      "assumptions",
      Value::fromString(
          "Independent normal observations and KNOWN population sigma; "
          "otherwise only an asymptotic approximation, not Student t."));
  out->definir("method", Value::fromString("normal_mean_known_sigma"));
  return Value::fromOwnedObject(std::move(out));
}
} // namespace Calc::Statistics
