#include "std/calc/algebra/calc_equations.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/algebra/calc_algebra.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace Calc::Equations {
namespace {
struct Root {
  Value value;
  unsigned multiplicity;
  bool certified;
};
void add(std::vector<Root> &roots, const Rational &r,
         unsigned multiplicity = 1) {
  for (auto &root : roots)
    if (root.certified && compare(rational(root.value), r) == 0) {
      root.multiplicity += multiplicity;
      return;
    }
  roots.push_back({number(r), multiplicity, true});
}
void quadratic(const Polynomial &p, std::vector<Root> &out) {
  const auto disc = p[1] * p[1] - Rational(Integer("4")) * p[2] * p[0];
  Rational root;
  if (exactSquareRoot(disc, root)) {
    add(out, (Rational() - p[1] - root) / (Rational(Integer("2")) * p[2]));
    add(out, (Rational() - p[1] + root) / (Rational(Integer("2")) * p[2]));
    return;
  }
  const double a = p[2].real(), b = p[1].real(), c = p[0].real(),
               scale = std::max({std::abs(a), std::abs(b), std::abs(c)});
  const double aa = a / scale, bb = b / scale, cc = c / scale,
               d = bb * bb - 4 * aa * cc;
  if (aa == 0 || (b != 0 && bb == 0) || (c != 0 && cc == 0) ||
      (d == 0 && !disc.zero()) || (d < 0) != disc.numerator.negative())
    fail("Quadratica nao cabe na escala Real aproximada; use coeficientes "
         "exatos com raizes certificaveis.",
         JLErrorCode::CALC_DOMAIN);
  if (d >= 0) {
    const auto q = -0.5 * (bb + std::copysign(std::sqrt(d), bb));
    if (q == 0)
      fail("Quadratica abaixo da resolucao numerica disponivel.",
           JLErrorCode::CALC_CONVERGENCE);
    out.push_back({number(std::complex<double>(q / aa, 0)), 1, false});
    out.push_back({number(std::complex<double>(cc / q, 0)), 1, false});
  } else {
    const auto r = std::sqrt(std::complex<double>(d, 0));
    out.push_back({number((-bb - r) / (2 * aa)), 1, false});
    out.push_back({number((-bb + r) / (2 * aa)), 1, false});
  }
}
std::vector<std::complex<double>> numeric(const Polynomial &p, double tolerance,
                                          unsigned limit,
                                          unsigned &iterations) {
  const auto n = p.size() - 1;
  if (n > 32)
    fail("Raizes numericas limitadas a grau 32.", JLErrorCode::CALC_RESOURCE);
  std::vector<double> values;
  for (auto &c : p)
    values.push_back(c.real());
  double logScale = -std::numeric_limits<double>::infinity();
  const auto leading = std::abs(values.back());
  for (std::size_t i = 0; i < n; ++i)
    if (values[i] != 0)
      logScale = std::max(logScale,
                          (std::log(std::abs(values[i])) - std::log(leading)) /
                              (n - i));
  logScale = std::max(0.0, logScale) + std::log(2.0);
  if (logScale > std::log(std::numeric_limits<double>::max()) - 2)
    fail("Escala das raizes excede Real.", JLErrorCode::CALC_DOMAIN);
  const double scale = std::exp(logScale);
  std::vector<double> coefficients(n + 1);
  coefficients[n] = 1;
  for (std::size_t i = 0; i < n; ++i)
    if (values[i] != 0) {
      coefficients[i] = std::copysign(
          std::exp(std::log(std::abs(values[i])) - std::log(leading) +
                   (double(i) - n) * logScale),
          std::signbit(values[i]) != std::signbit(values.back()) ? -1.0 : 1.0);
      if (coefficients[i] == 0)
        fail("Escalonamento polinomial perde coeficiente nao nulo em Real.",
             JLErrorCode::CALC_DOMAIN);
    }
  auto evaluate = [&](std::complex<double> x) {
    std::complex<double> y = 1;
    for (auto i = n; i-- > 0;)
      y = y * x + coefficients[i];
    return y;
  };
  std::vector<std::complex<double>> roots;
  for (std::size_t i = 0; i < n; ++i)
    roots.push_back(std::polar(1.0, 2 * std::acos(-1.0) * (i + 0.371) / n));
  for (iterations = 1; iterations <= limit; ++iterations) {
    const auto previous = roots;
    double change = 0, residual = 0;
    for (std::size_t i = 0; i < n; ++i) {
      std::complex<double> divisor = 1;
      for (std::size_t j = 0; j < n; ++j)
        if (i != j)
          divisor *= previous[i] - previous[j];
      if (std::abs(divisor) < 1e-30)
        fail("Raizes proximas/repetidas impedem convergencia certificada deste "
             "metodo.",
             JLErrorCode::CALC_CONVERGENCE);
      const auto delta = evaluate(previous[i]) / divisor;
      roots[i] = previous[i] - delta;
      if (!std::isfinite(roots[i].real()) || !std::isfinite(roots[i].imag()))
        fail("Raizes numericas divergiram.", JLErrorCode::CALC_CONVERGENCE);
      change = std::max(change, std::abs(delta));
      residual = std::max(residual, std::abs(evaluate(roots[i])));
    }
    if (change <= tolerance && residual <= tolerance * 10) {
      for (auto &r : roots) {
        r *= scale;
        if (std::abs(r.imag()) <= tolerance * (1 + std::abs(r.real())))
          r = {r.real(), 0};
      }
      return roots;
    }
  }
  fail("Raizes polinomiais nao convergiram no limite de iteracoes.",
       JLErrorCode::CALC_CONVERGENCE);
}
Rational realKey(const Root &root) {
  if (root.certified)
    return rational(root.value);
  std::ostringstream s;
  s << std::setprecision(17) << complex(root.value).real();
  return Rational::parse(s.str());
}
} // namespace
Value solve(const Tree &t, const Value *options) {
  if (t->kind != Node::Kind::Equation)
    fail("Equacao exige uma igualdade.", JLErrorCode::CALC_SYNTAX);
  double tolerance = 1e-10;
  unsigned limit = 2048;
  if (options) {
    if (options->tipo != ValueType::OBJECT || !options->objeto)
      fail("Opcoes de equacao devem ser objeto.", JLErrorCode::CALC_TYPE);
    for (auto &[key, value] : options->objeto->itens()) {
      if (key == "tolerancia" || key == "tolerance")
        tolerance = real(value);
      else if (key == "iteracoes" || key == "iterations") {
        auto n = real(value);
        if (n < 1 || n > 20000 || n != std::floor(n))
          fail("Iteracoes devem ser inteiras entre 1 e 20000.",
               JLErrorCode::CALC_DOMAIN);
        limit = static_cast<unsigned>(n);
      } else
        fail("Opcao de equacao desconhecida: " + key, JLErrorCode::CALC_TYPE);
    }
    if (tolerance < 1e-14 || tolerance > 1e-2)
      fail("Tolerancia deve pertencer a [1e-14,1e-2].",
           JLErrorCode::CALC_DOMAIN);
  }
  const auto vars = variables(t);
  if (vars.size() > 1)
    fail("Use o resolvedor de sistemas lineares para varias variaveis.",
         JLErrorCode::CALC_UNSUPPORTED);
  const auto variable = vars.empty() ? "x" : *vars.begin();
  auto p = polynomial(
      std::make_shared<Node>(Node{Node::Kind::Binary, "-", t->children, 0}),
      variable);
  while (p.size() > 1 && p.back().zero())
    p.pop_back();
  const auto degree = p.size() - 1;
  std::vector<Root> roots;
  std::string status = "solved", method = "exact_polynomial";
  unsigned iterations = 0;
  auto warnings = std::make_shared<List>();
  if (!degree)
    status = p[0].zero() ? "infinite_solutions" : "no_solution";
  else {
    if (degree > 2) {
      std::vector<Rational> rationalRoots;
      try {
        p = Algebra::rationalRootFactors(p, rationalRoots);
        for (auto &r : rationalRoots)
          add(roots, r);
      } catch (const JLRuntimeError &e) {
        if (e.code != JLErrorCode::CALC_UNSUPPORTED)
          throw;
        rationalRoots.clear();
        warnings->adicionar(Value::fromString(
            "Busca racional limitada; usando aproximacao numerica."));
      }
      method = "rational_deflation";
    }
    if (p.size() == 2)
      add(roots, (Rational() - p[0]) / p[1]);
    else if (p.size() == 3)
      quadratic(p, roots);
    else if (p.size() > 3) {
      method = "durand_kerner_scaled";
      for (auto &r : numeric(p, tolerance, limit, iterations))
        roots.push_back({number(r), 1, false});
    }
  }
  bool exact = true, known = true;
  std::string domain = "real";
  for (auto &r : roots) {
    exact &= r.certified;
    known &= r.certified;
    if (!r.certified && complex(r.value).imag() != 0)
      domain = "complex";
  }
  if (!exact)
    warnings->adicionar(Value::fromString(
        "Raizes aproximadas; multiplicidades nao certificadas. Convergencia "
        "numerica nao e uma prova de exatidao."));
  std::sort(roots.begin(), roots.end(), [](const Root &a, const Root &b) {
    const auto c = compare(realKey(a), realKey(b));
    if (c)
      return c < 0;
    return (a.certified ? 0 : complex(a.value).imag()) <
           (b.certified ? 0 : complex(b.value).imag());
  });
  auto solutions = std::make_shared<List>(),
       multiplicities = std::make_shared<List>(),
       names = std::make_shared<List>();
  std::string presentation;
  for (auto &r : roots) {
    solutions->adicionar(r.value);
    multiplicities->adicionar(r.certified ? Value::fromNumber(r.multiplicity)
                                          : Value::null());
    if (!presentation.empty())
      presentation += ", ";
    presentation += variable + " = " + r.value.toString();
  }
  if (!vars.empty())
    names->adicionar(Value::fromString(variable));
  if (presentation.empty())
    presentation = status;
  auto result = std::make_shared<Object>();
  for (auto name : {"solutions", "solucoes"})
    result->definir(name, Value::fromOwnedLista(solutions));
  for (auto name : {"variables", "variaveis"})
    result->definir(name, Value::fromOwnedLista(names));
  for (auto name : {"exact", "exato"})
    result->definir(name, Value::fromBoolean(exact));
  for (auto name : {"domain", "dominio"})
    result->definir(name, Value::fromString(domain));
  for (auto name : {"status", "estado"})
    result->definir(name, Value::fromString(status));
  for (auto name : {"type", "tipo"})
    result->definir(name, Value::fromString(degree == 0   ? "constant"
                                            : degree == 1 ? "linear"
                                            : degree == 2 ? "quadratic"
                                            : degree == 3 ? "cubic"
                                            : degree == 4 ? "quartic"
                                                          : "polynomial"));
  result->definir("variable", Value::fromString(variable));
  result->definir("method", Value::fromString(method));
  result->definir("multiplicities", Value::fromOwnedLista(multiplicities));
  result->definir("multiplicitiesKnown", Value::fromBoolean(known));
  result->definir("tolerance", Value::fromNumber(tolerance));
  result->definir("iterations", Value::fromNumber(iterations));
  result->definir("converged", Value::fromBoolean(status == "solved"));
  result->definir("warnings", Value::fromOwnedLista(warnings));
  result->definirRepresentacao(presentation);
  return Value::fromOwnedObject(result);
}
} // namespace Calc::Equations
