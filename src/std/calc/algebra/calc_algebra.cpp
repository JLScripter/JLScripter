#include "std/calc/algebra/calc_algebra.hpp"
#include <algorithm>
#include <cctype>
#include <numeric>
#include <sstream>

namespace Calc::Algebra {
namespace {
using Powers = std::map<std::string, unsigned>;
unsigned degree(const Powers &p) {
  unsigned result = 0;
  for (auto &[name, n] : p)
    result += n;
  return result;
}
struct Order {
  bool operator()(const Powers &a, const Powers &b) const {
    if (degree(a) != degree(b))
      return degree(a) > degree(b);
    return a > b;
  }
};
using Terms = std::map<Powers, Rational, Order>;
Tree make(Node::Kind kind, std::string value, std::vector<Tree> children = {}) {
  return std::make_shared<Node>(
      Node{kind, std::move(value), std::move(children), 0});
}
Tree constant(const Rational &v) { return parse(v.text()); }
Tree binary(const char *op, Tree a, Tree b) {
  return make(Node::Kind::Binary, op, {std::move(a), std::move(b)});
}
void add(Terms &out, const Powers &power, const Rational &coefficient) {
  if (coefficient.zero())
    return;
  auto it = out.find(power);
  if (it == out.end())
    out.emplace(power, coefficient);
  else {
    it->second = it->second + coefficient;
    if (it->second.zero())
      out.erase(it);
  }
  if (out.size() > 1024)
    fail("Normalizacao excede 1024 termos.", JLErrorCode::CALC_RESOURCE);
}
Terms multiply(const Terms &a, const Terms &b, std::size_t &budget) {
  Terms out;
  for (auto &[x, c] : a)
    for (auto &[y, d] : b) {
      if (++budget > 131072)
        fail("Expansao excede 131072 produtos.", JLErrorCode::CALC_RESOURCE);
      auto key = x;
      for (auto &[name, n] : y)
        key[name] += n;
      if (degree(key) > 64)
        fail("Polinomio excede grau total 64.", JLErrorCode::CALC_RESOURCE);
      add(out, key, c * d);
    }
  return out;
}
Terms terms(const Tree &t, std::size_t &budget, unsigned depth = 0) {
  if (depth > 128)
    fail("Normalizacao excede profundidade 128.", JLErrorCode::CALC_RESOURCE);
  if (t->kind == Node::Kind::Number) {
    auto c = Rational::parse(t->value);
    return c.zero() ? Terms{} : Terms{{Powers{}, c}};
  }
  if (t->kind == Node::Kind::Variable && variables(t).size())
    return {{Powers{{t->value, 1}}, Rational(Integer("1"))}};
  if (t->kind == Node::Kind::Unary) {
    auto a = terms(t->children[0], budget, depth + 1);
    if (t->value == "-")
      for (auto &[key, value] : a)
        value = Rational() - value;
    return a;
  }
  if (t->kind == Node::Kind::Binary) {
    auto a = terms(t->children[0], budget, depth + 1),
         b = terms(t->children[1], budget, depth + 1);
    if (t->value == "+" || t->value == "-") {
      for (auto &[power, c] : b)
        add(a, power, t->value == "-" ? Rational() - c : c);
      return a;
    }
    if (t->value == "*")
      return multiply(a, b, budget);
    const bool isConstant =
        b.empty() || (b.size() == 1 && b.begin()->first.empty());
    const auto coefficient = b.empty() ? Rational() : b.begin()->second;
    if (t->value == "/" && isConstant) {
      if (coefficient.zero())
        fail("Divisao por zero.", JLErrorCode::CALC_DOMAIN);
      for (auto &[key, value] : a)
        value = value / coefficient;
      return a;
    }
    if (t->value == "^" && isConstant) {
      const auto &n = coefficient;
      if (compare(n.denominator, Integer("1")) == 0 &&
          !n.numerator.negative() && compare(n.numerator, Integer("64")) <= 0) {
        Terms out{{Powers{}, Rational(Integer("1"))}};
        auto exponent = std::stoi(n.numerator.text());
        while (exponent) {
          if (exponent & 1)
            out = multiply(out, a, budget);
          exponent >>= 1;
          if (exponent)
            a = multiply(a, a, budget);
        }
        return out;
      }
    }
  }
  fail("Operacao requer polinomios exatos de grau total ate 64, com divisores "
       "constantes nao nulos.",
       JLErrorCode::CALC_UNSUPPORTED);
}
Tree monomial(const Powers &power) {
  Tree result;
  for (auto &[name, n] : power) {
    auto part = make(Node::Kind::Variable, name);
    if (n != 1)
      part = binary("^", part, make(Node::Kind::Number, std::to_string(n)));
    result = result ? binary("*", result, part) : part;
  }
  return result;
}
Tree tree(const Terms &values) {
  Tree result;
  for (auto &[power, c] : values) {
    if (c.zero())
      continue;
    const auto magnitude = Rational(c.numerator.abs(), c.denominator);
    auto term = monomial(power);
    if (!term)
      term = constant(magnitude);
    else if (compare(magnitude, Rational(Integer("1"))))
      term = binary("*", constant(magnitude), term);
    if (!result)
      result =
          c.numerator.negative() ? make(Node::Kind::Unary, "-", {term}) : term;
    else
      result = binary(c.numerator.negative() ? "-" : "+", result, term);
  }
  return result ? result : constant(Rational());
}
void trim(Polynomial &p) {
  while (p.size() > 1 && p.back().zero())
    p.pop_back();
}
Rational at(const Polynomial &p, const Rational &x) {
  Rational result;
  for (auto i = p.size(); i-- > 0;)
    result = result * x + p[i];
  return result;
}
Polynomial divideRoot(const Polynomial &p, const Rational &x) {
  Polynomial q(p.size() - 1);
  q.back() = p.back();
  for (auto i = q.size() - 1; i-- > 0;)
    q[i] = p[i + 1] + x * q[i + 1];
  return q;
}
std::vector<unsigned long long> divisors(const Integer &value) {
  const auto v = value.abs();
  if (compare(v, Integer("1000000")) > 0)
    fail("Busca racional de fatores limita coeficientes primitivos a 10^6; use "
         "equacao numerica.",
         JLErrorCode::CALC_UNSUPPORTED);
  const auto n = std::stoull(v.text());
  std::vector<unsigned long long> out;
  for (unsigned long long i = 1; i <= n / i; ++i)
    if (n % i == 0) {
      out.push_back(i);
      if (i != n / i)
        out.push_back(n / i);
    }
  std::sort(out.begin(), out.end());
  return out;
}
} // namespace
Tree normalize(const Tree &value) {
  std::size_t budget = 0;
  return tree(terms(value, budget));
}
bool equivalent(const Tree &a, const Tree &b) {
  if (render(a) == render(b))
    return true;
  std::size_t budget = 0;
  auto x = terms(a, budget), y = terms(b, budget);
  for (auto &[power, c] : y)
    add(x, power, Rational() - c);
  return x.empty();
}
Tree collect(const Tree &value, const std::string &variable) {
  if (variable.empty() ||
      (!std::isalpha(static_cast<unsigned char>(variable[0])) &&
       variable[0] != '_') ||
      !std::all_of(variable.begin(), variable.end(),
                   [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
    fail("Variavel de coleta invalida.", JLErrorCode::CALC_SYNTAX);
  std::size_t budget = 0;
  auto source = terms(value, budget);
  std::map<unsigned, Terms, std::greater<unsigned>> groups;
  for (auto &[power, c] : source) {
    auto other = power;
    unsigned exponent = 0;
    auto found = other.find(variable);
    if (found != other.end()) {
      exponent = found->second;
      other.erase(found);
    }
    add(groups[exponent], other, c);
  }
  Tree out;
  for (auto &[n, values] : groups) {
    auto item = tree(values);
    if (n)
      item = binary("*", item, monomial(Powers{{variable, n}}));
    out = out ? binary("+", out, item) : item;
  }
  return out ? out : constant(Rational());
}
Polynomial rationalRootFactors(Polynomial p, std::vector<Rational> &roots) {
  trim(p);
  while (p.size() > 3) {
    if (p[0].zero()) {
      roots.emplace_back();
      p.erase(p.begin());
      continue;
    }
    Integer denominator("1");
    for (auto &c : p)
      denominator =
          (denominator / gcd(denominator, c.denominator)) * c.denominator;
    std::vector<Integer> integers;
    Integer content;
    for (auto &c : p) {
      integers.push_back(c.numerator * (denominator / c.denominator));
      content = gcd(content, integers.back());
    }
    auto numerators = divisors(integers.front() / content),
         denominators = divisors(integers.back() / content);
    bool found = false;
    unsigned attempts = 0;
    for (auto n : numerators) {
      if (found)
        break;
      for (auto d : denominators) {
        if (found)
          break;
        for (int sign : {-1, 1}) {
          if (++attempts > 131072)
            fail("Busca racional excedeu 131072 candidatos.",
                 JLErrorCode::CALC_RESOURCE);
          Rational candidate(Integer((sign < 0 ? "-" : "") + std::to_string(n)),
                             Integer(std::to_string(d)));
          if (at(p, candidate).zero()) {
            roots.push_back(candidate);
            p = divideRoot(p, candidate);
            found = true;
            break;
          }
        }
      }
    }
    if (!found)
      break;
  }
  return p;
}
Tree factor(const Tree &value) {
  auto vars = variables(value);
  if (vars.size() > 1)
    fail("Fatoracao certificada desta etapa e univariada sobre racionais.",
         JLErrorCode::CALC_UNSUPPORTED);
  const auto variable = vars.empty() ? "x" : *vars.begin();
  auto p = polynomial(value, variable);
  if (p.size() == 1)
    return constant(p[0]);
  std::vector<Rational> roots;
  p = rationalRootFactors(p, roots);
  if (p.size() == 3) {
    Rational square;
    if (exactSquareRoot(p[1] * p[1] - Rational(Integer("4")) * p[2] * p[0],
                        square)) {
      roots.push_back((Rational() - p[1] - square) /
                      (Rational(Integer("2")) * p[2]));
      roots.push_back((Rational() - p[1] + square) /
                      (Rational(Integer("2")) * p[2]));
      p = {p[2]};
    }
  } else if (p.size() == 2) {
    roots.push_back((Rational() - p[0]) / p[1]);
    p = {p[1]};
  } else if (p.size() > 4)
    fail("Fatoracao remanescente de grau maior que 3 ainda nao certificada.",
         JLErrorCode::CALC_UNSUPPORTED);
  std::sort(roots.begin(), roots.end(),
            [](auto &a, auto &b) { return compare(a, b) > 0; });
  Tree result;
  for (auto &root : roots) {
    auto part =
        binary(root.numerator.negative() ? "+" : "-",
               make(Node::Kind::Variable, variable),
               constant(Rational(root.numerator.abs(), root.denominator)));
    result = result ? binary("*", result, part) : part;
  }
  if (p.size() > 1) {
    auto part = polynomialTree(p, variable);
    result = result ? binary("*", result, part) : part;
  } else if (compare(p[0], Rational(Integer("1"))))
    result = result ? binary("*", constant(p[0]), result) : constant(p[0]);
  return result ? result : constant(Rational(Integer("1")));
}
namespace {
int precedence(const Tree &t) {
  if (t->kind == Node::Kind::Binary)
    return t->value == "+" || t->value == "-"   ? 1
           : t->value == "*" || t->value == "/" ? 2
                                                : 3;
  return t->kind == Node::Kind::Unary ? 3 : 4;
}
std::string format(const Tree &t, int parent = 0, bool right = false) {
  std::string out;
  if (t->children.empty())
    out = t->value;
  else if (t->kind == Node::Kind::Call)
    out = t->value + "(" + format(t->children[0]) + ")";
  else if (t->kind == Node::Kind::Unary)
    out = t->value + format(t->children[0], 3);
  else {
    const auto level = precedence(t);
    out = format(t->children[0], level) +
          (level == 1 ? " " + t->value + " " : t->value) +
          format(t->children[1], level, true);
  }
  if (precedence(t) < parent ||
      (right && precedence(t) == parent && parent <= 2))
    return "(" + out + ")";
  return out;
}
} // namespace
std::string pretty(const Tree &t) { return format(t); }
} // namespace Calc::Algebra
