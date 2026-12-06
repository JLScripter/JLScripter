#include "diagnostics/runtime_error.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/math/native_math.hpp"
#include "std/calc/algebra/calc_algebra.hpp"
#include "std/calc/calculus/calc_calculus.hpp"
#include "std/calc/calculus/calc_domain.hpp"
#include "std/calc/core/calc_engine.hpp"
#include "std/calc/core/calc_expression.hpp"
#include "std/calc/core/calc_resources.hpp"
#include "std/calc/finance/calc_finance.hpp"
#include "std/calc/linear_algebra/calc_linear.hpp"
#include "std/calc/numerical/calc_numerical.hpp"
#include "std/calc/probability/calc_probability.hpp"
#include "std/calc/statistics/calc_statistics.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace Calc;
enum class Op {
  factorExpression,
  collectExpression,
  expressionVariables,
  equivalentExpressions,
  solveLinear,
  matrixRank,
  matrixDeterminant,
  matrixInverse,
  matrixLU,
  matrixQR,
  matrixCholesky,
  matrixMultiply,
  matrixTranspose,
  matrixNorm,
  numericRoot,
  minimize,
  maximize,
  futureValue,
  presentValue,
  simpleInterest,
  netPresentValue,
  internalReturn,
  priceSchedule,
  sacSchedule,
  percentile,
  quartiles,
  polynomialRegression,
  confidence,
  normalQuantile,
  binomialCumulative,
  poissonCumulative,
  exponentialDensity,
  exponentialCumulative,
  uniformDensity,
  uniformCumulative,
  normalSample,
  integerModulo,
  modularExponent,
  modularReciprocal,
  congruent,
  fibonacci,
  polar,
  fromPolar,
  complexExponential,
  complexLogarithm,
  constantInfo,
  configure,
  clearASTCache,
  evaluateExpression,
  makeExpression,
  replaceExpression,
  structuralEqual,
  simplifyExpression,
  solveEquation,
  makeBigInteger,
  makeDecimal,
  makeRational,
  makeComplex,
  addNumbers,
  subtractNumbers,
  multiplyNumbers,
  divideNumbers,
  powerNumbers,
  magnitude,
  conjugate,
  argument,
  greatestDivisor,
  leastMultiple,
  prime,
  factorInteger,
  differentiate,
  integratePolynomial,
  integrateNumeric,
  polynomialLimit,
  mean,
  median,
  mode,
  populationVariance,
  sampleVariance,
  standardDeviation,
  covariance,
  correlation,
  regression,
  factorial,
  combinations,
  permutations,
  normalDensity,
  normalCumulative,
  binomial,
  poisson,
  convertUnits,
  compoundInterest
};
std::map<std::string, Value> bindings(const Value &v) {
  std::map<std::string, Value> result;
  if (v.tipo != ValueType::OBJECT || !v.objeto)
    fail("Variaveis devem ser objeto explicito.", JLErrorCode::CALC_TYPE);
  for (const auto &[key, value] : v.objeto->itens()) {
    // Exact bindings may exceed the Real range; polynomial evaluation does not
    // require an approximate conversion just to validate the input type.
    if (!std::dynamic_pointer_cast<Number>(value.nativo))
      Calc::complex(value);
    result[key] = value;
  }
  return result;
}
int integer(const Value &v, int max = 20000) {
  const double n = real(v);
  if (n < 0 || n > max || std::floor(n) != n)
    fail("Esperado inteiro de 0 a " + std::to_string(max) + ".",
         JLErrorCode::CALC_DOMAIN);
  return static_cast<int>(n);
}
Integer exactInteger(const Value &v) {
  auto n = rational(v);
  if (compare(n.denominator, Integer("1")))
    fail("Esperado inteiro exato.", JLErrorCode::CALC_TYPE);
  return n.numerator;
}
std::vector<double> data(const Value &v) {
  if (v.tipo != ValueType::LISTA || !v.lista)
    fail("Esperada lista de numeros.", JLErrorCode::CALC_TYPE);
  if (v.lista->valores.empty() || v.lista->valores.size() > 1000000)
    fail("Lista deve ter de 1 a 1000000 itens.", JLErrorCode::CALC_RESOURCE);
  std::vector<double> out;
  for (const auto &i : v.lista->valores)
    out.push_back(real(i));
  return out;
}
struct Moments {
  long double xx = 0, yy = 0, xy = 0, mx = 0, my = 0;
  std::size_t n = 0;
};
Moments moments(const Value &a, const Value &b) {
  const auto x = data(a), y = data(b);
  if (x.size() != y.size())
    fail("Listas devem ter mesmo tamanho.", JLErrorCode::CALC_DOMAIN);
  Moments m;
  for (std::size_t i = 0; i < x.size(); ++i) {
    ++m.n;
    auto dx = x[i] - m.mx, dy = y[i] - m.my;
    m.mx += dx / m.n;
    m.my += dy / m.n;
    m.xx += dx * (x[i] - m.mx);
    m.yy += dy * (y[i] - m.my);
    m.xy += dx * (y[i] - m.my);
  }
  return m;
}
Value object(std::initializer_list<std::pair<std::string, Value>> fields) {
  auto o = std::make_shared<Object>();
  for (auto &f : fields)
    o->definir(f.first, f.second);
  return Value::fromOwnedObject(o);
}
Value native(const char *name, const std::vector<Value> &args) {
  return NativeMath::modulo().executarNativo(name, args);
}
Value numericOperation(const std::string &op, const char *legacy,
                       const std::vector<Value> &a) {
  if (a[0].tipo != ValueType::NATIVE_OBJECT &&
      a[1].tipo != ValueType::NATIVE_OBJECT)
    return native(legacy, a);
  return arithmetic(op, a[0], a[1]);
}
struct Unit {
  const char *dimension;
  const char *scale;
  const char *offset;
};
Value convert(const std::vector<Value> &a) {
  const auto fromName = text(a[1]), toName = text(a[2]);
  const auto angle = [](const std::string &s) {
    return s == "rad" || s == "deg" || s == "turn";
  };
  if (angle(fromName) || angle(toName)) {
    if (!angle(fromName) || !angle(toName))
      fail("Unidades dimensionalmente incompativeis.",
           JLErrorCode::CALC_DOMAIN);
    if (fromName == toName)
      return number(rational(a[0]));
    if (fromName != "rad" && toName != "rad")
      return number(rational(a[0]) *
                    Rational(Integer(fromName == "deg" ? "1" : "360"),
                             Integer(toName == "turn" ? "360" : "1")));
    const auto scale = [](const std::string &s) {
      return s == "rad"   ? 1.0
             : s == "deg" ? std::acos(-1.0) / 180
                          : 2 * std::acos(-1.0);
    };
    return number(std::complex<double>(
        rational(a[0]).real() * scale(fromName) / scale(toName), 0));
  }
  static const std::map<std::string, Unit> units = {
      {"m", {"length", "1", "0"}},
      {"km", {"length", "1000", "0"}},
      {"cm", {"length", "0.01", "0"}},
      {"mm", {"length", "0.001", "0"}},
      {"in", {"length", "0.0254", "0"}},
      {"ft", {"length", "0.3048", "0"}},
      {"kg", {"mass", "1", "0"}},
      {"g", {"mass", "0.001", "0"}},
      {"mg", {"mass", "0.000001", "0"}},
      {"lb", {"mass", "0.45359237", "0"}},
      {"s", {"time", "1", "0"}},
      {"ms", {"time", "0.001", "0"}},
      {"min", {"time", "60", "0"}},
      {"h", {"time", "3600", "0"}},
      {"day", {"time", "86400", "0"}},
      {"K", {"temperature", "1", "0"}},
      {"C", {"temperature", "1", "273.15"}},
      {"F", {"temperature", "5/9", "459.67"}},
      {"m2", {"area", "1", "0"}},
      {"km2", {"area", "1000000", "0"}},
      {"cm2", {"area", "0.0001", "0"}},
      {"ha", {"area", "10000", "0"}},
      {"m3", {"volume", "1", "0"}},
      {"L", {"volume", "0.001", "0"}},
      {"mL", {"volume", "0.000001", "0"}},
      {"m/s", {"speed", "1", "0"}},
      {"km/h", {"speed", "5/18", "0"}},
      {"Pa", {"pressure", "1", "0"}},
      {"kPa", {"pressure", "1000", "0"}},
      {"bar", {"pressure", "100000", "0"}},
      {"atm", {"pressure", "101325", "0"}},
      {"J", {"energy", "1", "0"}},
      {"kJ", {"energy", "1000", "0"}},
      {"Wh", {"energy", "3600", "0"}},
      {"kWh", {"energy", "3600000", "0"}},
      {"m/s2", {"acceleration", "1", "0"}},
      {"ft/s2", {"acceleration", "0.3048", "0"}},
      {"W", {"power", "1", "0"}},
      {"kW", {"power", "1000", "0"}},
      {"MW", {"power", "1000000", "0"}},
      {"Hz", {"frequency", "1", "0"}},
      {"kHz", {"frequency", "1000", "0"}},
      {"MHz", {"frequency", "1000000", "0"}}};
  auto from = units.find(text(a[1])), to = units.find(text(a[2]));
  if (from == units.end() || to == units.end())
    fail("Unidade nao registrada.", JLErrorCode::CALC_DOMAIN);
  if (std::string(from->second.dimension) != to->second.dimension)
    fail("Unidades dimensionalmente incompativeis.", JLErrorCode::CALC_DOMAIN);
  auto scale = [](const char *s) {
    std::string v(s);
    auto i = v.find('/');
    return i == std::string::npos ? Rational::parse(v)
                                  : Rational::parse(v.substr(0, i)) /
                                        Rational::parse(v.substr(i + 1));
  };
  auto base = (rational(a[0]) + Rational::parse(from->second.offset)) *
              scale(from->second.scale);
  if (std::string(from->second.dimension) == "temperature" &&
      base.numerator.negative())
    fail("Temperatura abaixo do zero absoluto.", JLErrorCode::CALC_DOMAIN);
  return number(base / scale(to->second.scale) -
                Rational::parse(to->second.offset));
}
Value invoke(Op op, const std::vector<Value> &a) {
  switch (op) {
  case Op::configure:
    return Resources::configure(a.empty() ? nullptr : &a[0]);
  case Op::clearASTCache:
    return Resources::clearCache();
  case Op::integerModulo:
    return number(Rational(modulo(exactInteger(a[0]), exactInteger(a[1]))));
  case Op::modularExponent:
    return number(Rational(modularPower(exactInteger(a[0]), exactInteger(a[1]),
                                        exactInteger(a[2]))));
  case Op::modularReciprocal:
    return number(
        Rational(modularInverse(exactInteger(a[0]), exactInteger(a[1]))));
  case Op::congruent:
    return Value::fromBoolean(
        modulo(exactInteger(a[0]) - exactInteger(a[1]), exactInteger(a[2]))
            .zero());
  case Op::fibonacci: {
    const auto n = integer(a[0], 20000);
    Integer previous, current("1");
    for (int i = 0; i < n; ++i) {
      auto next = previous + current;
      previous = std::move(current);
      current = std::move(next);
    }
    return number(Rational(previous));
  }
  case Op::polar: {
    const auto z = Calc::complex(a[0]);
    if (z == std::complex<double>())
      fail("Argumento polar indefinido em zero.", JLErrorCode::CALC_DOMAIN);
    return object({{"magnitude", finite(std::abs(z))},
                   {"angle", finite(std::arg(z))},
                   {"exact", Value::fromBoolean(false)}});
  }
  case Op::fromPolar: {
    const auto radius = real(a[0]), angle = real(a[1]);
    if (radius < 0)
      fail("Raio polar deve ser nao negativo.", JLErrorCode::CALC_DOMAIN);
    return number(std::polar(radius, angle));
  }
  case Op::complexExponential:
    return number(std::exp(Calc::complex(a[0])));
  case Op::complexLogarithm: {
    const auto z = Calc::complex(a[0]);
    if (z == std::complex<double>())
      fail("Logaritmo complexo indefinido em zero.", JLErrorCode::CALC_DOMAIN);
    return number(std::log(z));
  }
  case Op::constantInfo: {
    const auto name = text(a[0]);
    Value value;
    const char *unit = "1", *source = "C++ libm, binary64";
    bool exact = false;
    if (name == "PI" || name == "pi")
      value = number(std::complex<double>(std::acos(-1.0), 0));
    else if (name == "E")
      value = number(std::complex<double>(std::exp(1.0), 0));
    else if (name == "PHI" || name == "phi")
      value = number(std::complex<double>((1 + std::sqrt(5.0)) / 2, 0));
    else {
      exact = true;
      source = "SI 2019; BIPM SI Brochure, defining constants";
      if (name == "c") {
        value = number(Rational::parse("299792458"));
        unit = "m/s";
      } else if (name == "h") {
        value = number(Rational::parse("6.62607015e-34"));
        unit = "J s";
      } else if (name == "e") {
        value = number(Rational::parse("1.602176634e-19"));
        unit = "C";
      } else
        fail("Constante desconhecida; disponiveis PI,E,PHI,c,h,e.",
             JLErrorCode::CALC_DOMAIN);
    }
    return object(
        {{"value", value},
         {"unit", Value::fromString(unit)},
         {"exact", Value::fromBoolean(exact)},
         {"precision", Value::fromString(exact ? "exact SI defining value"
                                               : "binary64 approximate")},
         {"source", Value::fromString(source)}});
  }
  case Op::futureValue:
    return Finance::future(a[0]);
  case Op::simpleInterest:
    return Finance::future(a[0], true);
  case Op::presentValue:
    return Finance::present(a[0]);
  case Op::netPresentValue:
    return Finance::npv(a[0], a[1]);
  case Op::internalReturn:
    return Finance::irr(a[0], a.size() > 1 ? &a[1] : nullptr);
  case Op::priceSchedule:
    return Finance::schedule(a[0], false);
  case Op::sacSchedule:
    return Finance::schedule(a[0], true);
  case Op::percentile:
    return Statistics::percentile(a[0], a[1]);
  case Op::quartiles:
    return Statistics::quartiles(a[0]);
  case Op::polynomialRegression:
    return Statistics::polynomialRegression(a[0], a[1], a[2]);
  case Op::confidence:
    return Statistics::confidence(a[0], a[1], a.size() > 2 ? &a[2] : nullptr);
  case Op::normalQuantile:
    return finite(Probability::normalQuantile(real(a[0])));
  case Op::binomialCumulative:
    return Probability::binomial(a, true);
  case Op::poissonCumulative:
    return Probability::poisson(a, true);
  case Op::exponentialDensity:
    return Probability::exponential(a, false);
  case Op::exponentialCumulative:
    return Probability::exponential(a, true);
  case Op::uniformDensity:
    return Probability::uniform(a, false);
  case Op::uniformCumulative:
    return Probability::uniform(a, true);
  case Op::normalSample:
    return Probability::sampleNormal(a);
  case Op::numericRoot:
    return Numerical::root(a[0], a[1], a[2]);
  case Op::minimize:
    return Numerical::optimize(a[0], a[1], a[2], false);
  case Op::maximize:
    return Numerical::optimize(a[0], a[1], a[2], true);
  case Op::solveLinear:
    return Linear::solve(a[0], a[1]);
  case Op::matrixRank:
    return Linear::rank(a[0]);
  case Op::matrixDeterminant:
    return Linear::determinant(a[0]);
  case Op::matrixInverse:
    return Linear::inverse(a[0]);
  case Op::matrixLU:
    return Linear::lu(a[0]);
  case Op::matrixQR:
    return Linear::qr(a[0]);
  case Op::matrixCholesky:
    return Linear::cholesky(a[0]);
  case Op::matrixMultiply:
    return Linear::multiply(a[0], a[1]);
  case Op::matrixTranspose:
    return Linear::transpose(a[0]);
  case Op::matrixNorm:
    return Linear::norm(a[0]);
  case Op::factorExpression:
    return symbolic(Algebra::factor(expression(a[0])), true,
                    Domain::source(a[0]));
  case Op::collectExpression:
    return symbolic(Algebra::collect(expression(a[0]), text(a[1])), true,
                    Domain::source(a[0]));
  case Op::equivalentExpressions: {
    if (Domain::descriptions(Domain::source(a[0])) !=
        Domain::descriptions(Domain::source(a[1])))
      fail("Equivalencia nao certificada entre dominios diferentes.",
           JLErrorCode::CALC_UNSUPPORTED);
    return Value::fromBoolean(
        Algebra::equivalent(expression(a[0]), expression(a[1])));
  }
  case Op::expressionVariables: {
    auto values = std::make_shared<List>();
    for (auto &name : variables(expression(a[0])))
      values->adicionar(Value::fromString(name));
    return Value::fromOwnedLista(values);
  }
  case Op::evaluateExpression: {
    auto values =
        a.size() > 1 ? bindings(a[1]) : std::map<std::string, Value>{};
    if (auto e = std::dynamic_pointer_cast<Expression>(a[0].nativo);
        e && e->originalDomain)
      Domain::validate(e->originalDomain, values);
    return evaluate(expression(a[0]), values);
  }
  case Op::makeExpression:
    return symbolic(expression(a[0]));
  case Op::replaceExpression: {
    const auto values = bindings(a[1]);
    auto domain = Domain::source(a[0]);
    Domain::validate(domain, values, true);
    auto t = substitute(expression(a[0]), values);
    domain = substitute(domain, values);
    if (variables(t).empty() && Domain::variables(domain).empty()) {
      Domain::validate(domain, {});
      return evaluate(t);
    }
    return symbolic(t, false, domain);
  }
  case Op::structuralEqual:
    return Value::fromBoolean(render(expression(a[0])) ==
                              render(expression(a[1])));
  case Op::simplifyExpression:
    return symbolic(simplify(expression(a[0])), false, Domain::source(a[0]));
  case Op::solveEquation:
    return equation(expression(a[0]), a.size() > 1 ? &a[1] : nullptr);
  case Op::makeBigInteger:
    return number(Rational(exactInteger(a[0])));
  case Op::makeDecimal:
    if (a.size() == 2)
      return native("decimal", a);
    else
      return number(rational(a[0]));
  case Op::makeRational:
    return number(Rational(exactInteger(a[0]), exactInteger(a[1])));
  case Op::makeComplex:
    return number(std::complex<double>(real(a[0]), real(a[1])));
  case Op::addNumbers:
    return numericOperation("+", "somar", a);
  case Op::subtractNumbers:
    return numericOperation("-", "subtrair", a);
  case Op::multiplyNumbers:
    return numericOperation("*", "multiplicar", a);
  case Op::divideNumbers:
    return numericOperation("/", "dividir", a);
  case Op::powerNumbers:
    return numericOperation("^", "potencia", a);
  case Op::magnitude:
    return finite(std::abs(Calc::complex(a[0])));
  case Op::conjugate:
    return number(std::conj(Calc::complex(a[0])));
  case Op::argument:
    if (Calc::complex(a[0]) == std::complex<double>())
      fail("Argumento indefinido em zero.", JLErrorCode::CALC_DOMAIN);
    else
      return finite(std::arg(Calc::complex(a[0])));
  case Op::greatestDivisor:
    return number(Rational(gcd(exactInteger(a[0]), exactInteger(a[1]))));
  case Op::leastMultiple: {
    auto x = exactInteger(a[0]), y = exactInteger(a[1]);
    return number(
        Rational(x.zero() || y.zero() ? Integer() : (x / gcd(x, y) * y).abs()));
  }
  case Op::prime:
  case Op::factorInteger: {
    const double n = real(a[0]);
    if (n < 1 || n > 1e12 || n != std::floor(n))
      fail("Primalidade/fatoracao exige inteiro de 1 a 10^12.",
           JLErrorCode::CALC_DOMAIN);
    auto v = static_cast<std::uint64_t>(n), original = v;
    auto out = std::make_shared<List>();
    for (std::uint64_t p = 2; p <= v / p; p += (p == 2 ? 1 : 2)) {
      while (v % p == 0) {
        out->adicionar(finite(static_cast<double>(p)));
        v /= p;
      }
    }
    if (v > 1)
      out->adicionar(finite(static_cast<double>(v)));
    return op == Op::prime
               ? Value::fromBoolean(original >= 2 && out->valores.size() == 1)
               : Value::fromOwnedLista(out);
  }
  case Op::differentiate: {
    auto t = expression(a[0]);
    const auto variable = text(a[1]);
    const auto order = a.size() > 2 ? integer(a[2], 16) : 1;
    for (int i = 0; i < order; ++i) {
      t = derivative(t, variable);
      try {
        t = simplify(t);
      } catch (const JLRuntimeError &e) {
        if (e.code != JLErrorCode::CALC_UNSUPPORTED)
          throw;
      }
    }
    return symbolic(t, false, Domain::source(a[0]));
  }
  case Op::integratePolynomial: {
    return symbolic(Calculus::integrate(expression(a[0]), text(a[1])), false,
                    Domain::source(a[0]));
  }
  case Op::polynomialLimit: {
    return Calculus::limit(expression(a[0]), text(a[1]), a[2],
                           a.size() > 3 ? &a[3] : nullptr);
  }
  case Op::integrateNumeric:
    return Numerical::integrate(a);
  case Op::mean:
    return native("media", a);
  case Op::median:
    return native("mediana", a);
  case Op::mode:
    return native("moda", a);
  case Op::populationVariance:
  case Op::sampleVariance:
  case Op::standardDeviation: {
    auto m = moments(a[0], a[0]);
    if (op == Op::sampleVariance && m.n < 2)
      fail("Amostra precisa de dois valores.", JLErrorCode::CALC_DOMAIN);
    auto v =
        static_cast<double>(m.xx / (op == Op::sampleVariance ? m.n - 1 : m.n));
    return finite(op == Op::standardDeviation ? std::sqrt(std::max(0.0, v))
                                              : v);
  }
  case Op::covariance:
  case Op::correlation:
  case Op::regression: {
    auto m = moments(a[0], a[1]);
    if (op == Op::covariance)
      return finite(static_cast<double>(m.xy / m.n));
    if (m.xx <= 0 || (m.yy <= 0 && op == Op::correlation))
      fail("Distribuicao degenerada: variancia zero.",
           JLErrorCode::CALC_DOMAIN);
    const auto r = m.yy > 0 ? m.xy / std::sqrt(m.xx * m.yy) : 0;
    if (op == Op::correlation)
      return finite(static_cast<double>(std::clamp(r, -1.0L, 1.0L)));
    const auto slope = m.xy / m.xx, intercept = m.my - slope * m.mx;
    return object({{"slope", finite(static_cast<double>(slope))},
                   {"inclinacao", finite(static_cast<double>(slope))},
                   {"intercept", finite(static_cast<double>(intercept))},
                   {"rSquared", finite(static_cast<double>(r * r))}});
  }
  case Op::factorial:
  case Op::combinations:
  case Op::permutations: {
    const int n = integer(a[0], 1000),
              k = op == Op::factorial ? n : integer(a[1], 1000);
    if (k > n)
      fail("k deve ser menor ou igual a n.", JLErrorCode::CALC_DOMAIN);
    Integer result("1");
    for (int i = 1; i <= k; ++i) {
      result = result * Integer(std::to_string(n - k + i));
      if (op == Op::combinations)
        result = result / Integer(std::to_string(i));
    }
    return number(Rational(result));
  }
  case Op::normalDensity:
  case Op::normalCumulative: {
    const auto x = real(a[0]), mean = real(a[1]), sigma = real(a[2]);
    if (sigma <= 0)
      fail("Desvio deve ser positivo.", JLErrorCode::CALC_DOMAIN);
    const auto z = (static_cast<long double>(x) - mean) / sigma;
    return finite(
        op == Op::normalCumulative
            ? Probability::normalCDF(static_cast<double>(z))
            : static_cast<double>(std::exp(-0.5L * z * z) /
                                  (static_cast<long double>(sigma) *
                                   std::sqrt(2.0L * std::acos(-1.0L)))));
  }
  case Op::binomial:
    return Probability::binomial(a);
  case Op::poisson:
    return Probability::poisson(a);
  case Op::convertUnits:
    return convert(a);
  case Op::compoundInterest: {
    if (a[0].tipo != ValueType::OBJECT)
      fail("Opcoes financeiras devem ser objeto.", JLErrorCode::CALC_TYPE);
    const auto &o = *a[0].objeto;
    auto get = [&](const char *pt, const char *en) {
      if (o.existe(pt))
        return o.obter(pt);
      if (o.existe(en))
        return o.obter(en);
      fail(std::string("Campo ausente: ") + pt, JLErrorCode::CALC_TYPE);
    };
    auto capital = get("capital", "principal"), rate = get("taxa", "rate");
    const auto periods = integer(get("periodos", "periods"), 1200);
    auto numeric = [](const Value &v) {
      return v.tipo == ValueType::STRING ? real(number(rational(v))) : real(v);
    };
    bool exact = true;
    Rational total;
    const auto fractional = [](const Value &v) {
      return v.tipo == ValueType::NUMBER && v.numero != std::floor(v.numero);
    };
    if (fractional(capital) || fractional(rate)) {
      const auto p = numeric(capital), r = numeric(rate);
      if (p < 0 || r <= -1)
        fail("Capital nao negativo e taxa maior que -1 exigidos.",
             JLErrorCode::CALC_DOMAIN);
      exact = false;
      const auto amount = p * std::pow(1 + r, periods);
      finite(amount);
      if (amount > 1e13)
        fail("Dinheiro aproximado excede faixa segura.",
             JLErrorCode::CALC_DOMAIN);
      std::ostringstream s;
      s << std::fixed << std::setprecision(2) << std::round(amount * 100) / 100;
      total = Rational::parse(s.str());
    } else {
      const auto p = rational(capital), r = rational(rate);
      if (p.numerator.negative() || compare(r, Rational(Integer("-1"))) <= 0)
        fail("Capital nao negativo e taxa maior que -1 exigidos.",
             JLErrorCode::CALC_DOMAIN);
      total = periods ? p * power(Rational(Integer("1")) + r, periods) : p;
      auto cents = total * Rational(Integer("100"));
      auto rounded = (cents.numerator * Integer("2") + cents.denominator) /
                     (cents.denominator * Integer("2"));
      total = Rational(rounded, Integer("100"));
    }
    return object(
        {{"montante", number(total)},
         {"amount", number(total)},
         {"exact", Value::fromBoolean(exact)},
         {"periodicity", Value::fromString("rate per supplied period")},
         {"rounding", Value::fromString("half-up, 2 decimals, final amount")}});
  }
  }
  fail("Operacao Calc nao registrada.", JLErrorCode::CALC_UNSUPPORTED);
}
} // namespace
void CalcEngine::registerFunctions(Module &module) {
  const auto reg = [](Module &owner, Op id, const char *pt, const char *en,
                      std::size_t minimum, std::size_t maximum,
                      const char *parameters, const char *returns,
                      const char *documentation) {
    FunctionSpec spec;
    spec.name = pt;
    if (std::string(pt) != en)
      spec.aliases = {en};
    spec.documentation = documentation;
    spec.omitMissingTrailingParameters = true;
    std::istringstream names(parameters);
    std::string name;
    while (std::getline(names, name, ',')) {
      ParameterSpec parameter(
          name); // Domain-specific numeric overloads stay in Calc.
      parameter.position = spec.parameters.size();
      parameter.required = spec.parameters.size() < minimum;
      spec.parameters.push_back(std::move(parameter));
    }
    if (minimum > maximum || spec.parameters.size() != maximum)
      throw std::logic_error("Calc catalog arity/parameter mismatch.");
    spec.returns.documentation = returns;
    std::istringstream types(returns);
    while (std::getline(types, name, '|')) {
      const auto type =
          name == "CalcNumber" || name == "CalcExpression"
              ? ValueType::NATIVE_OBJECT
          : name == "number" ? ValueType::NUMBER
          : name == "list"   ? ValueType::LISTA
          : name == "object" ? ValueType::OBJECT
          : name == "boolean"
              ? ValueType::BOOLEAN
              : throw std::logic_error("Unknown Calc return type: " + name);
      if (std::find(spec.returns.types.begin(), spec.returns.types.end(),
                    type) == spec.returns.types.end())
        spec.returns.types.push_back(type);
    }
    const auto handler = [id, operation = owner.getNome() + "." +
                                          pt](const std::vector<Value> &args) {
      try {
        return invoke(id, args);
      } catch (JLRuntimeError &error) {
        error.function = operation;
        if (error.hint.empty())
          switch (error.code) {
          case JLErrorCode::CALC_TYPE:
            error.hint = "Confira tipos, bindings e a precisao exata exigida "
                         "pela operacao.";
            break;
          case JLErrorCode::CALC_SYNTAX:
            error.hint = "Confira a gramatica matematica fechada e a coluna "
                         "indicada na expressao.";
            break;
          case JLErrorCode::CALC_RESOURCE:
            error.hint = "Reduza grau, termos, bits ou tamanho da entrada; "
                         "consulte calc.configurar().";
            break;
          case JLErrorCode::CALC_CONVERGENCE:
            error.hint = "Revise intervalo, dominio, tolerancias e limite de "
                         "iteracoes; convergencia nao e garantida.";
            break;
          case JLErrorCode::CALC_UNSUPPORTED:
            error.hint = "Use apenas o subconjunto documentado; o motor nao "
                         "certificou esta transformacao.";
            break;
          default:
            error.hint = "Confira denominadores, dimensoes, dominio matematico "
                         "e limites Real da operacao.";
            break;
          }
        throw;
      }
    };
    // Explicitly promote only the legacy spellings in this catalog. Unrelated
    // aliases such as sum(lista) and randomDecimal retain NativeMath semantics.
    owner.definirNativo(std::move(spec), handler, true);
  };
  auto stats = std::make_unique<Module>("calc.estatistica"),
       probability = std::make_unique<Module>("calc.probabilidade"),
       units = std::make_unique<Module>("calc.unidades"),
       finance = std::make_unique<Module>("calc.financeiro"),
       linear = std::make_unique<Module>("calc.algebraLinear"),
       optimization = std::make_unique<Module>("calc.otimizar");
  Module &root = module, &statsOwner = *stats, &probabilityOwner = *probability,
         &unitsOwner = *units, &financeOwner = *finance, &linearOwner = *linear,
         &optimizationOwner = *optimization;
#define JLS_OWNER_root root
#define JLS_OWNER_stats statsOwner
#define JLS_OWNER_probability probabilityOwner
#define JLS_OWNER_units unitsOwner
#define JLS_OWNER_finance financeOwner
#define JLS_OWNER_linear linearOwner
#define JLS_OWNER_optimization optimizationOwner
#define JLS_CALC(scope, id, pt, en, min, max, params, returns, doc)            \
  reg(JLS_OWNER_##scope, Op::id, pt, en, min, max, params, returns, doc);
#include "std/calc/calc_functions.def"
#undef JLS_CALC
#undef JLS_OWNER_root
#undef JLS_OWNER_stats
#undef JLS_OWNER_probability
#undef JLS_OWNER_units
#undef JLS_OWNER_finance
#undef JLS_OWNER_linear
#undef JLS_OWNER_optimization
  module.definirSubmodulo("estatistica", std::move(stats));
  module.definir("statistics", module.obter("estatistica"));
  module.definirSubmodulo("probabilidade", std::move(probability));
  module.definir("probability", module.obter("probabilidade"));
  module.definirSubmodulo("unidades", std::move(units));
  module.definir("units", module.obter("unidades"));
  module.definirSubmodulo("financeiro", std::move(finance));
  module.definir("finance", module.obter("financeiro"));
  module.definirSubmodulo("algebraLinear", std::move(linear));
  module.definir("linearAlgebra", module.obter("algebraLinear"));
  module.definirSubmodulo("otimizar", std::move(optimization));
  module.definir("optimize", module.obter("otimizar"));
}
