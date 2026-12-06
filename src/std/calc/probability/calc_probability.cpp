#include "std/calc/probability/calc_probability.hpp"
#include "runtime/core/list.hpp"
#include "std/calc/core/calc_number.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace Calc::Probability {
namespace {
unsigned integer(const Value &v, unsigned max) {
  const auto n = real(v);
  if (n < 0 || n > max || n != std::floor(n))
    fail("Esperado inteiro nao negativo ate " + std::to_string(max),
         JLErrorCode::CALC_DOMAIN);
  return static_cast<unsigned>(n);
}
double logBinomial(unsigned n, unsigned k, double p) {
  if (p == 0)
    return k == 0 ? 0 : -INFINITY;
  if (p == 1)
    return k == n ? 0 : -INFINITY;
  return std::lgamma(n + 1.0) - std::lgamma(k + 1.0) -
         std::lgamma(n - k + 1.0) + k * std::log(p) + (n - k) * std::log1p(-p);
}
double addLog(double a, double b) {
  if (!std::isfinite(a))
    return b;
  if (!std::isfinite(b))
    return a;
  const auto high = std::max(a, b);
  return high + std::log1p(std::exp(std::min(a, b) - high));
}
} // namespace
double normalCDF(double z) { return 0.5 * std::erfc(-z / std::sqrt(2.0)); }
double normalQuantile(double p) {
  if (!(p > 0 && p < 1))
    fail("Quantil normal exige probabilidade estritamente entre 0 e 1.",
         JLErrorCode::CALC_DOMAIN);
  if (p == 0.5)
    return 0;
  const auto tail = std::min(p, 1 - p);
  double low = 0, high = 40;
  for (unsigned i = 0; i < 160; ++i) {
    auto middle = low / 2 + high / 2,
         probability = 0.5 * std::erfc(middle / std::sqrt(2.0));
    if (probability > tail)
      low = middle;
    else
      high = middle;
    if (high - low <= 1e-13 * (1 + middle))
      break;
  }
  const auto value = low / 2 + high / 2;
  return p < 0.5 ? -value : value;
}
Value binomial(const std::vector<Value> &a, bool cumulative) {
  const auto n = integer(a[0], 20000), k = integer(a[1], 20000);
  const auto p = real(a[2]);
  if (k > n || p < 0 || p > 1)
    fail("Parametros binomiais invalidos.", JLErrorCode::CALC_DOMAIN);
  if (!cumulative)
    return finite(std::exp(logBinomial(n, k, p)));
  double logSum = -INFINITY;
  for (unsigned i = 0; i <= k; ++i)
    logSum = addLog(logSum, logBinomial(n, i, p));
  return finite(std::clamp(std::exp(logSum), 0.0, 1.0));
}
Value poisson(const std::vector<Value> &a, bool cumulative) {
  const auto k = integer(a[0], 20000);
  const auto lambda = real(a[1]);
  if (lambda < 0)
    fail("Lambda deve ser nao negativo.", JLErrorCode::CALC_DOMAIN);
  if (lambda == 0)
    return finite(cumulative || k == 0 ? 1 : 0);
  const auto mass = [&](unsigned j) {
    return j * std::log(lambda) - lambda - std::lgamma(j + 1.0);
  };
  if (!cumulative)
    return finite(std::exp(mass(k)));
  double logSum = -INFINITY;
  for (unsigned i = 0; i <= k; ++i)
    logSum = addLog(logSum, mass(i));
  return finite(std::clamp(std::exp(logSum), 0.0, 1.0));
}
Value exponential(const std::vector<Value> &a, bool cumulative) {
  const auto x = real(a[0]), rate = real(a[1]);
  if (rate <= 0)
    fail("Taxa exponencial deve ser positiva.", JLErrorCode::CALC_DOMAIN);
  if (x < 0)
    return finite(0);
  return finite(cumulative ? -std::expm1(-rate * x)
                           : rate * std::exp(-rate * x));
}
Value uniform(const std::vector<Value> &a, bool cumulative) {
  const auto x = real(a[0]), low = real(a[1]), high = real(a[2]);
  if (!(low < high))
    fail("Uniforme exige inicio < fim.", JLErrorCode::CALC_DOMAIN);
  const auto span = static_cast<long double>(high) - low;
  if (cumulative)
    return finite(
        x <= low ? 0
        : x >= high
            ? 1
            : static_cast<double>((static_cast<long double>(x) - low) / span));
  return finite(x < low || x > high ? 0 : static_cast<double>(1 / span));
}
Value sampleNormal(const std::vector<Value> &a) {
  const auto mean = real(a[0]), sigma = real(a[1]);
  const auto count = integer(a[2], 100000);
  if (sigma <= 0)
    fail("Amostragem normal exige desvio positivo.", JLErrorCode::CALC_DOMAIN);
  std::uint64_t seed;
  if (a.size() > 3) {
    auto value = rational(a[3]);
    if (compare(value.denominator, Integer("1")) ||
        value.numerator.negative() || BN_num_bits(value.numerator.get()) > 64)
      fail("Seed deve ser inteiro exato de 0 a 2^64-1.",
           JLErrorCode::CALC_DOMAIN);
    seed = std::stoull(value.numerator.text());
  } else {
    std::random_device device;
    seed = (static_cast<std::uint64_t>(device()) << 32) ^ device();
  }
  std::mt19937_64 engine(seed);
  std::normal_distribution<double> distribution(mean, sigma);
  auto out = std::make_shared<List>();
  out->valores.reserve(count);
  for (unsigned i = 0; i < count; ++i)
    out->adicionar(finite(distribution(engine)));
  return Value::fromOwnedLista(std::move(out));
}
} // namespace Calc::Probability
