#include "std/calc/calculus/calc_calculus.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/algebra/calc_algebra.hpp"
#include <algorithm>
#include <cmath>

namespace Calc::Calculus {
namespace {
Tree node(Node::Kind kind, std::string value, std::vector<Tree> children = {}) {
  return std::make_shared<Node>(
      Node{kind, std::move(value), std::move(children), 0});
}
Tree constant(const Rational &r) { return parse(r.text()); }
Tree integer(int n) { return constant(Rational(Integer(std::to_string(n)))); }
Tree binary(const char *op, Tree a, Tree b) {
  return node(Node::Kind::Binary, op, {std::move(a), std::move(b)});
}
Tree call(const char *name, Tree a) {
  return node(Node::Kind::Call, name, {std::move(a)});
}
bool depends(const Tree &t, const std::string &v) {
  return variables(t).count(v) != 0;
}
Polynomial linear(const Tree &t, const std::string &v) {
  auto p = polynomial(t, v);
  if (p.size() > 2)
    fail("Primitiva requer argumento afim.", JLErrorCode::CALC_UNSUPPORTED);
  return p;
}
constexpr unsigned order = 16;
using Series = std::vector<Rational>;
Series sum(Series a, const Series &b, int sign = 1) {
  a.resize(order + 1);
  for (unsigned i = 0; i <= order; ++i)
    a[i] = a[i] + (sign > 0 ? b[i] : Rational() - b[i]);
  return a;
}
Series product(const Series &a, const Series &b) {
  Series out(order + 1);
  for (unsigned i = 0; i <= order; ++i)
    if (!a[i].zero())
      for (unsigned j = 0; j + i <= order; ++j)
        if (!b[j].zero())
          out[i + j] = out[i + j] + a[i] * b[j];
  return out;
}
Series inverse(const Series &a) {
  if (a[0].zero())
    fail("Serie requer denominador nao nulo no ponto.",
         JLErrorCode::CALC_UNSUPPORTED);
  Series out(order + 1);
  out[0] = Rational(Integer("1")) / a[0];
  for (unsigned k = 1; k <= order; ++k) {
    Rational value;
    for (unsigned i = 1; i <= k; ++i)
      value = value + a[i] * out[k - i];
    out[k] = (Rational() - value) / a[0];
  }
  return out;
}
Series series(const Tree &t, const std::string &v, const Rational &point,
              unsigned depth = 0) {
  if (depth > 64)
    fail("Serie local excede profundidade 64.", JLErrorCode::CALC_RESOURCE);
  Series out(order + 1);
  if (t->kind == Node::Kind::Number) {
    out[0] = Rational::parse(t->value);
    return out;
  }
  if (t->kind == Node::Kind::Variable && t->value == v) {
    out[0] = point;
    out[1] = Rational(Integer("1"));
    return out;
  }
  if (t->kind == Node::Kind::Unary) {
    out = series(t->children[0], v, point, depth + 1);
    if (t->value == "-")
      for (auto &c : out)
        c = Rational() - c;
    return out;
  }
  if (t->kind == Node::Kind::Binary) {
    auto a = series(t->children[0], v, point, depth + 1),
         b = series(t->children[1], v, point, depth + 1);
    if (t->value == "+")
      return sum(a, b);
    if (t->value == "-")
      return sum(a, b, -1);
    if (t->value == "*")
      return product(a, b);
    if (t->value == "/")
      return product(a, inverse(b));
    if (t->value == "^" && !depends(t->children[1], v)) {
      auto n = rational(evaluate(t->children[1]));
      if (compare(n.denominator, Integer("1")) ||
          compare(n.numerator.abs(), Integer("64")) > 0)
        fail("Serie de potencia exige expoente inteiro ate 64.",
             JLErrorCode::CALC_UNSUPPORTED);
      int exponent = std::stoi(n.numerator.text());
      if (exponent < 0) {
        a = inverse(a);
        exponent = -exponent;
      }
      out[0] = Rational(Integer("1"));
      while (exponent) {
        if (exponent & 1)
          out = product(out, a);
        exponent >>= 1;
        if (exponent)
          a = product(a, a);
      }
      return out;
    }
  }
  if (t->kind == Node::Kind::Call) {
    auto a = series(t->children[0], v, point, depth + 1);
    const auto &name = t->value;
    const bool sine = name == "sin" || name == "seno",
               cosine = name == "cos" || name == "cosseno",
               exponential = name == "exp",
               logarithm = name == "ln" || name == "log";
    if (logarithm) {
      if (compare(a[0], Rational(Integer("1"))))
        fail("Serie de ln requer argumento 1 no ponto.",
             JLErrorCode::CALC_UNSUPPORTED);
      a[0] = Rational();
    } else if (!a[0].zero())
      fail("Serie transcendental certificada requer argumento 0 (ln requer 1).",
           JLErrorCode::CALC_UNSUPPORTED);
    if (!sine && !cosine && !exponential && !logarithm)
      fail("Funcao sem serie local certificada.",
           JLErrorCode::CALC_UNSUPPORTED);
    Series power(order + 1);
    power[0] = Rational(Integer("1"));
    Integer factorial("1");
    for (unsigned k = 0; k <= order; ++k) {
      if (k) {
        power = product(power, a);
        factorial = factorial * Integer(std::to_string(k));
      }
      Rational coefficient;
      if (exponential)
        coefficient = Rational(Integer("1"), factorial);
      if (sine && (k % 2))
        coefficient = Rational(Integer(k % 4 == 1 ? "1" : "-1"), factorial);
      if (cosine && !(k % 2))
        coefficient = Rational(Integer(k % 4 == 0 ? "1" : "-1"), factorial);
      if (logarithm && k)
        coefficient =
            Rational(Integer(k % 2 ? "1" : "-1"), Integer(std::to_string(k)));
      if (!coefficient.zero())
        for (unsigned i = 0; i <= order; ++i)
          out[i] = out[i] + coefficient * power[i];
    }
    return out;
  }
  fail("Limite fora das series locais certificadas.",
       JLErrorCode::CALC_UNSUPPORTED);
}
unsigned first(const Series &s) {
  unsigned i = 0;
  while (i <= order && s[i].zero())
    ++i;
  return i;
}
Value infinity(int sign, const std::string &side, const char *method) {
  auto o = std::make_shared<Object>();
  o->definir("status", Value::fromString("infinite"));
  o->definir("value", Value::fromString(sign < 0 ? "-infinity" : "+infinity"));
  o->definir("side", Value::fromString(side));
  o->definir("method", Value::fromString(method));
  o->definir("exact", Value::fromBoolean(true));
  o->definirRepresentacao(sign < 0 ? "-infinity" : "+infinity");
  return Value::fromOwnedObject(o);
}
} // namespace
Tree integrate(const Tree &t, const std::string &v, unsigned depth) {
  if (depth > 64)
    fail("Primitiva excede profundidade 64.", JLErrorCode::CALC_RESOURCE);
  auto x = node(Node::Kind::Variable, v);
  if (!depends(t, v))
    return binary("*", t, x);
  try {
    auto p = polynomial(t, v);
    if (p.size() > 64)
      fail("Primitiva excederia grau 64.", JLErrorCode::CALC_RESOURCE);
    Polynomial result(p.size() + 1);
    for (std::size_t i = 0; i < p.size(); ++i)
      result[i + 1] = p[i] / Rational(Integer(std::to_string(i + 1)));
    return polynomialTree(result, v);
  } catch (const JLRuntimeError &e) {
    if (e.code != JLErrorCode::CALC_UNSUPPORTED)
      throw;
  }
  if (t->kind == Node::Kind::Unary)
    return node(t->kind, t->value, {integrate(t->children[0], v, depth + 1)});
  if (t->kind == Node::Kind::Binary) {
    auto a = t->children[0], b = t->children[1];
    if (t->value == "+" || t->value == "-")
      return binary(t->value.c_str(), integrate(a, v, depth + 1),
                    integrate(b, v, depth + 1));
    if (t->value == "*" && !depends(a, v))
      return binary("*", a, integrate(b, v, depth + 1));
    if (t->value == "*" && !depends(b, v))
      return binary("*", b, integrate(a, v, depth + 1));
    if (t->value == "/" && !depends(a, v))
      return binary("*", a,
                    integrate(binary("^", b, integer(-1)), v, depth + 1));
    if (t->value == "^" && !depends(b, v)) {
      auto p = linear(a, v);
      const auto n = rational(evaluate(b)), next = n + Rational(Integer("1"));
      if (p.size() < 2 || p[1].zero())
        return binary("*", t, x);
      if (next.zero())
        return binary("/", call("ln", call("abs", a)), constant(p[1]));
      return binary("/", binary("^", a, constant(next)), constant(p[1] * next));
    }
  }
  if (t->kind == Node::Kind::Call) {
    auto a = t->children[0];
    auto p = linear(a, v);
    if (p.size() < 2 || p[1].zero())
      return binary("*", t, x);
    Tree primitive;
    const auto &name = t->value;
    if (name == "exp")
      primitive = call("exp", a);
    if (name == "sin" || name == "seno")
      primitive = node(Node::Kind::Unary, "-", {call("cos", a)});
    if (name == "cos" || name == "cosseno")
      primitive = call("sin", a);
    if (name == "ln" || name == "log")
      primitive = binary("-", binary("*", a, call("ln", a)), a);
    if (primitive)
      return binary("/", primitive, constant(p[1]));
  }
  fail("Primitiva fora do conjunto certificado: polinomios, potencias afins, "
       "exp/sin/cos/ln afins e linearidade.",
       JLErrorCode::CALC_UNSUPPORTED);
}
Value limit(const Tree &t, const std::string &v, const Value &point,
            const Value *options) {
  std::string side = "both";
  if (options) {
    if (options->tipo != ValueType::OBJECT || !options->objeto)
      fail("Opcoes de limite devem ser objeto.", JLErrorCode::CALC_TYPE);
    for (auto &[name, value] : options->objeto->itens()) {
      if (name != "side" && name != "lado")
        fail("Opcao de limite desconhecida.", JLErrorCode::CALC_TYPE);
      side = text(value);
    }
    if (side == "esquerda")
      side = "left";
    if (side == "direita")
      side = "right";
    if (side == "ambos")
      side = "both";
    if (side != "left" && side != "right" && side != "both")
      fail("Lado deve ser left/right/both ou esquerda/direita/ambos.",
           JLErrorCode::CALC_TYPE);
  }
  auto numerator = t, denominator = integer(1);
  if (t->kind == Node::Kind::Binary && t->value == "/") {
    numerator = t->children[0];
    denominator = t->children[1];
  }
  if (point.tipo == ValueType::STRING) {
    const auto name = text(point);
    int direction =
        name == "infinito" || name == "+infinity" || name == "infinity" ? 1
        : name == "-infinito" || name == "-infinity"                    ? -1
                                                                        : 0;
    if (!direction)
      fail("Ponto textual deve indicar infinito.", JLErrorCode::CALC_TYPE);
    const auto a = polynomial(numerator, v), b = polynomial(denominator, v);
    if (b.size() == 1 && b[0].zero())
      fail("Denominador identicamente zero.", JLErrorCode::CALC_DOMAIN);
    if (a.size() < b.size())
      return number(Rational());
    const auto ratio = a.back() / b.back();
    if (a.size() == b.size())
      return number(ratio);
    int sign = ratio.numerator.negative() ? -1 : 1;
    if (direction < 0 && ((a.size() - b.size()) % 2))
      sign = -sign;
    return infinity(sign, side, "rational_asymptotic");
  }
  const auto at = rational(point);
  auto a = series(numerator, v, at), b = series(denominator, v, at);
  auto i = first(a), j = first(b);
  if (j > order)
    fail("Ordem do denominador nao certificada ate 16.",
         JLErrorCode::CALC_UNSUPPORTED);
  if (i > order) {
    if (Algebra::equivalent(numerator, integer(0)))
      return number(Rational());
    fail("Ordem do numerador nao certificada ate 16.",
         JLErrorCode::CALC_UNSUPPORTED);
  }
  if (i > j)
    return number(Rational());
  const auto ratio = a[i] / b[j];
  if (i == j)
    return number(ratio);
  int sign = ratio.numerator.negative() ? -1 : 1;
  const bool odd = ((j - i) % 2) != 0;
  if (side == "both" && odd)
    fail("Limite bilateral nao existe: limites laterais opostos.",
         JLErrorCode::CALC_DOMAIN);
  if (side == "left" && odd)
    sign = -sign;
  return infinity(sign, side, "exact_local_series");
}
} // namespace Calc::Calculus
