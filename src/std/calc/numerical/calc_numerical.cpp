#include "std/calc/numerical/calc_numerical.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/calculus/calc_domain.hpp"
#include <algorithm>
#include <cmath>

namespace Calc::Numerical {
namespace {
struct Options {
  double low = 0, high = 0, xTolerance = 1e-10, fTolerance = 1e-10;
  unsigned iterations = 512;
};
Options options(const Value &value) {
  if (value.tipo != ValueType::OBJECT || !value.objeto)
    fail("Opcoes numericas devem ser objeto.", JLErrorCode::CALC_TYPE);
  Options out;
  bool low = false, high = false;
  for (auto &[key, v] : value.objeto->itens()) {
    if (key == "inicio" || key == "start") {
      out.low = real(v);
      low = true;
    } else if (key == "fim" || key == "end") {
      out.high = real(v);
      high = true;
    } else if (key == "tolerancia" || key == "tolerance" || key == "xTolerance")
      out.xTolerance = real(v);
    else if (key == "fTolerance")
      out.fTolerance = real(v);
    else if (key == "iteracoes" || key == "iterations") {
      auto n = real(v);
      if (n < 1 || n > 10000 || n != std::floor(n))
        fail("Iteracoes devem pertencer a 1..10000.", JLErrorCode::CALC_DOMAIN);
      out.iterations = static_cast<unsigned>(n);
    } else
      fail("Opcao numerica desconhecida: " + key, JLErrorCode::CALC_TYPE);
  }
  if (!low || !high || out.low >= out.high)
    fail("Informe inicio < fim.", JLErrorCode::CALC_DOMAIN);
  if (out.xTolerance <= 0 || out.xTolerance > 1 || out.fTolerance <= 0 ||
      out.fTolerance > 1)
    fail("Tolerancias devem pertencer a (0,1].", JLErrorCode::CALC_DOMAIN);
  return out;
}
std::function<double(double)> function(const Value &expressionValue,
                                       const Value &variable) {
  auto tree = expression(expressionValue),
       domain = Domain::source(expressionValue);
  auto name = text(variable);
  return [tree, domain, name](double x) {
    std::map<std::string, Value> values{{name, finite(x)}};
    Domain::validate(domain, values);
    return real(evaluate(tree, values));
  };
}
Value result(const Search &r, double tolerance, const char *method,
             const char *warning) {
  auto out = std::make_shared<Object>();
  out->definir("point", finite(r.point));
  out->definir("ponto", finite(r.point));
  out->definir("x", finite(r.point));
  out->definir("value", finite(r.value));
  out->definir("valor", finite(r.value));
  out->definir("iterations", Value::fromNumber(r.iterations));
  out->definir("converged", Value::fromBoolean(true));
  out->definir("exact", Value::fromBoolean(false));
  out->definir("method", Value::fromString(method));
  out->definir("tolerance", finite(tolerance));
  out->definir("global", Value::fromBoolean(false));
  auto warnings = std::make_shared<List>();
  warnings->adicionar(Value::fromString(warning));
  out->definir("warnings", Value::fromOwnedLista(std::move(warnings)));
  out->definirRepresentacao("x = " + finite(r.point).toString() +
                            "\nvalor = " + finite(r.value).toString());
  return Value::fromOwnedObject(std::move(out));
}
} // namespace
Search bisect(const std::function<double(double)> &f, double low, double high,
              double xtol, double ftol, unsigned limit) {
  if (!(low < high) || xtol <= 0 || ftol <= 0 || limit == 0 || limit > 10000)
    fail("Intervalo/tolerancia/iteracoes invalidos.", JLErrorCode::CALC_DOMAIN);
  auto fl = f(low), fh = f(high);
  finite(fl);
  finite(fh);
  if (fl == 0)
    return {low, fl, 0};
  if (fh == 0)
    return {high, fh, 0};
  if (std::signbit(fl) == std::signbit(fh))
    fail("Intervalo nao baliza raiz por mudanca de sinal.",
         JLErrorCode::CALC_DOMAIN);
  for (unsigned i = 1; i <= limit; ++i) {
    const auto middle = low / 2 + high / 2, fm = f(middle);
    finite(fm);
    const auto width = static_cast<long double>(high) - low;
    if (fm == 0 ||
        (std::abs(fm) <= ftol && width <= xtol * (1 + std::abs(middle))))
      return {middle, fm, i};
    if (middle == low || middle == high)
      break;
    if (std::signbit(fm) == std::signbit(fl)) {
      low = middle;
      fl = fm;
    } else {
      high = middle;
      fh = fm;
    }
  }
  fail("Bissecao nao convergiu com residuo e tolerancia solicitados.",
       JLErrorCode::CALC_CONVERGENCE);
}
Value root(const Value &e, const Value &v, const Value &o) {
  auto config = options(o);
  auto answer = bisect(function(e, v), config.low, config.high,
                       config.xTolerance, config.fTolerance, config.iterations);
  return result(answer, config.xTolerance, "bisection",
                "Aproximacao condicionada a continuidade no intervalo; "
                "convergencia e numerica, nao solucao simbolica certificada.");
}
Value optimize(const Value &e, const Value &v, const Value &o, bool maximum) {
  auto config = options(o);
  auto f = function(e, v);
  auto score = [&](double x) {
    auto value = f(x);
    return maximum ? -value : value;
  };
  auto low = config.low, high = config.high;
  const double ratio = (std::sqrt(5.0) - 1) / 2;
  auto c = ratio * low + (1 - ratio) * high,
       d = (1 - ratio) * low + ratio * high, fc = score(c), fd = score(d);
  unsigned iterations = 0;
  for (; iterations < config.iterations; ++iterations) {
    if (static_cast<long double>(high) - low <=
        config.xTolerance * (1 + std::abs(low / 2 + high / 2)))
      break;
    if (fc <= fd) {
      high = d;
      d = c;
      fd = fc;
      c = ratio * low + (1 - ratio) * high;
      fc = score(c);
    } else {
      low = c;
      c = d;
      fc = fd;
      d = (1 - ratio) * low + ratio * high;
      fd = score(d);
    }
  }
  if (iterations == config.iterations)
    fail("Otimizacao nao convergiu no limite de iteracoes.",
         JLErrorCode::CALC_CONVERGENCE);
  auto point = low / 2 + high / 2, value = f(point);
  for (auto endpoint : {config.low, config.high}) {
    auto other = f(endpoint);
    if (maximum ? other > value : other < value) {
      point = endpoint;
      value = other;
    }
  }
  return result({point, value, iterations}, config.xTolerance, "golden_section",
                "Busca em intervalo com hipotese de unimodalidade nao provada. "
                "Nao certifica otimo global.");
}
Value integrate(const std::vector<Value> &a) {
  auto f = function(a[0], a[1]);
  const auto lo = real(a[2]), hi = real(a[3]);
  double absolute = 1e-8, relative = 0;
  unsigned maxEvaluations = 65536, maxDepth = 20;
  if (a.size() > 4) {
    if (a[4].tipo == ValueType::OBJECT && a[4].objeto) {
      for (auto &[key, v] : a[4].objeto->itens()) {
        if (key == "absoluteTolerance" || key == "toleranciaAbsoluta")
          absolute = real(v);
        else if (key == "relativeTolerance" || key == "toleranciaRelativa")
          relative = real(v);
        else if (key == "maxEvaluations" || key == "maxAvaliacoes") {
          auto n = real(v);
          if (n < 16 || n > 65536 || n != std::floor(n))
            fail("Avaliacoes devem pertencer a 16..65536.",
                 JLErrorCode::CALC_DOMAIN);
          maxEvaluations = static_cast<unsigned>(n);
        } else if (key == "maxDepth" || key == "profundidade") {
          auto n = real(v);
          if (n < 1 || n > 20 || n != std::floor(n))
            fail("Profundidade deve pertencer a 1..20.",
                 JLErrorCode::CALC_DOMAIN);
          maxDepth = static_cast<unsigned>(n);
        } else
          fail("Opcao de integral desconhecida: " + key,
               JLErrorCode::CALC_TYPE);
      }
    } else
      absolute = real(a[4]);
  }
  if (absolute <= 0 || absolute > 1 || relative < 0 || relative > 1)
    fail("Tolerancia absoluta em (0,1] e relativa em [0,1].",
         JLErrorCode::CALC_DOMAIN);
  if (lo == hi)
    return finite(0);
  unsigned calls = 0;
  auto eval = [&](double x) {
    if (++calls > maxEvaluations)
      fail("Integral excedeu limite de avaliacoes.",
           JLErrorCode::CALC_CONVERGENCE);
    return f(x);
  };
  auto estimate = [](double left, double right, double fl, double fm,
                     double fr) {
    return finite(static_cast<double>((static_cast<long double>(right) - left) *
                                      (static_cast<long double>(fl) +
                                       4 * static_cast<long double>(fm) + fr) /
                                      6))
        .numero;
  };
  std::function<double(double, double, double, double, double, double, double,
                       unsigned)>
      adaptive;
  adaptive = [&](double l, double r, double fl, double fm, double fr,
                 double whole, double tolerance, unsigned depth) {
    auto m = l / 2 + r / 2, lm = l / 2 + m / 2, rm = m / 2 + r / 2;
    auto f1 = eval(lm), f2 = eval(rm);
    auto left = estimate(l, m, fl, f1, fm), right = estimate(m, r, fm, f2, fr);
    const auto delta = static_cast<long double>(left) + right - whole;
    if (std::abs(delta) <= 15 * tolerance)
      return finite(static_cast<double>(left + static_cast<long double>(right) +
                                        delta / 15))
          .numero;
    if (!depth || m == l || m == r)
      fail("Integral nao convergiu.", JLErrorCode::CALC_CONVERGENCE);
    return finite(adaptive(l, m, fl, f1, fm, left, tolerance / 2, depth - 1) +
                  adaptive(m, r, fm, f2, fr, right, tolerance / 2, depth - 1))
        .numero;
  };
  auto l = std::min(lo, hi), r = std::max(lo, hi), m = l / 2 + r / 2;
  auto fl = eval(l), fm = eval(m), fr = eval(r),
       whole = estimate(l, r, fl, fm, fr);
  auto tolerance = std::max(absolute, relative * std::abs(whole));
  return finite((hi < lo ? -1 : 1) *
                adaptive(l, r, fl, fm, fr, whole, tolerance, maxDepth));
}
} // namespace Calc::Numerical
