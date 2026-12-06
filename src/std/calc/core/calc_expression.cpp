#include "std/calc/core/calc_expression.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/math/native_math.hpp"
#include "std/calc/algebra/calc_algebra.hpp"
#include "std/calc/algebra/calc_equations.hpp"
#include "std/calc/calculus/calc_domain.hpp"
#include "std/calc/core/calc_resources.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <limits>
#include <sstream>

namespace Calc {
namespace {
thread_local long derivativeBudget = -1;
Tree node(Node::Kind kind, std::string value, std::vector<Tree> children = {},
          std::size_t offset = 0) {
  if (derivativeBudget == 0)
    fail("Derivada excede 8192 nos novos.", JLErrorCode::CALC_RESOURCE);
  if (derivativeBudget > 0)
    --derivativeBudget;
  return std::make_shared<Node>(
      Node{kind, std::move(value), std::move(children), offset});
}
Tree constant(const std::string &s) { return node(Node::Kind::Number, s); }
Tree binary(const std::string &s, Tree a, Tree b) {
  return node(Node::Kind::Binary, s, {std::move(a), std::move(b)});
}
const std::map<std::string, std::string> &functions() {
  static const std::map<std::string, std::string> names = {
      {"sin", "seno"},
      {"seno", "seno"},
      {"cos", "cosseno"},
      {"cosseno", "cosseno"},
      {"tan", "tangente"},
      {"tangente", "tangente"},
      {"asin", "aseno"},
      {"aseno", "aseno"},
      {"acos", "acosseno"},
      {"acosseno", "acosseno"},
      {"atan", "atangente"},
      {"atangente", "atangente"},
      {"sqrt", "raiz"},
      {"raiz", "raiz"},
      {"cbrt", "raizCubica"},
      {"abs", "absoluto"},
      {"absoluto", "absoluto"},
      {"exp", "exp"},
      {"ln", "ln"},
      {"log", "ln"},
      {"floor", "piso"},
      {"ceil", "teto"},
      {"round", "arredondar"}};
  return names;
}
struct Token {
  std::string text;
  std::size_t offset;
  enum Type { Num, Id, Op, End } type;
};
class Parser {
  std::vector<Token> tokens;
  std::size_t cursor = 0;
  unsigned depth = 0;
  [[noreturn]] void error(const std::string &s) const {
    fail(s + " na coluna " + std::to_string(tokens[cursor].offset + 1) +
             " da expressao.",
         JLErrorCode::CALC_SYNTAX);
  }
  bool accept(const char *s) {
    if (tokens[cursor].text == s) {
      ++cursor;
      return true;
    }
    return false;
  }
  void expect(const char *s) {
    if (!accept(s))
      error(std::string("Esperado '") + s + "'");
  }
  Tree sum() {
    auto a = product();
    while (tokens[cursor].text == "+" || tokens[cursor].text == "-") {
      auto t = tokens[cursor++];
      a = node(Node::Kind::Binary, t.text, {a, product()}, t.offset);
    }
    return a;
  }
  Tree product() {
    auto a = unary();
    while (tokens[cursor].text == "*" || tokens[cursor].text == "/") {
      auto t = tokens[cursor++];
      a = node(Node::Kind::Binary, t.text, {a, unary()}, t.offset);
    }
    return a;
  }
  Tree unary() {
    if (++depth > Resources::limits().depth)
      fail("Expressao excede profundidade 128.", JLErrorCode::CALC_RESOURCE);
    Tree a;
    if (tokens[cursor].text == "+" || tokens[cursor].text == "-") {
      auto t = tokens[cursor++];
      a = node(Node::Kind::Unary, t.text, {unary()}, t.offset);
    } else {
      a = primary();
      while (accept("!"))
        a = node(Node::Kind::Call, "factorial", {a});
      if (accept("^"))
        a = binary("^", a, unary());
    }
    --depth;
    return a;
  }
  Tree primary() {
    const auto t = tokens[cursor];
    if (t.type == Token::Num) {
      ++cursor;
      return node(Node::Kind::Number, t.text, {}, t.offset);
    }
    if (t.type == Token::Id) {
      ++cursor;
      if (!accept("("))
        return node(Node::Kind::Variable, t.text, {}, t.offset);
      if (functions().count(t.text) == 0 && t.text != "factorial" &&
          t.text != "fatorial")
        error("Funcao matematica desconhecida: " + t.text);
      std::vector<Tree> args;
      if (!accept(")")) {
        do {
          args.push_back(sum());
          if (args.size() > 16)
            error("Argumentos demais");
        } while (accept(","));
        expect(")");
      }
      if (args.size() != 1)
        error("Funcao exige um argumento");
      return node(Node::Kind::Call, t.text, std::move(args), t.offset);
    }
    if (accept("(")) {
      auto a = sum();
      expect(")");
      return a;
    }
    error("Esperado numero, identificador ou parenteses");
  }

public:
  explicit Parser(const std::string &s) {
    if (s.empty() || s.size() > 65536)
      fail("Expressao deve ter de 1 a 65536 bytes.",
           JLErrorCode::CALC_RESOURCE);
    for (std::size_t i = 0; i < s.size();) {
      const auto start = i;
      const unsigned char c = s[i];
      if (std::isspace(c)) {
        ++i;
        continue;
      }
      if (std::isdigit(c) || c == '.') {
        bool digits = false;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
          ++i;
          digits = true;
        }
        if (i < s.size() && s[i] == '.') {
          ++i;
          while (i < s.size() &&
                 std::isdigit(static_cast<unsigned char>(s[i]))) {
            ++i;
            digits = true;
          }
        }
        if (!digits)
          fail("Numero invalido na coluna " + std::to_string(start + 1),
               JLErrorCode::CALC_SYNTAX);
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
          ++i;
          if (i < s.size() && (s[i] == '+' || s[i] == '-'))
            ++i;
          auto exp = i;
          while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
            ++i;
          if (i == exp)
            fail("Expoente incompleto.", JLErrorCode::CALC_SYNTAX);
        }
        tokens.push_back({s.substr(start, i - start), start, Token::Num});
      } else if (std::isalpha(c) || c == '_') {
        while (i < s.size() &&
               (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '_'))
          ++i;
        tokens.push_back({s.substr(start, i - start), start, Token::Id});
      } else if (std::string("+-*/^!(),=[];").find(c) != std::string::npos) {
        tokens.push_back({s.substr(i++, 1), start, Token::Op});
      } else
        fail("Caractere invalido na coluna " + std::to_string(i + 1),
             JLErrorCode::CALC_SYNTAX);
      if (tokens.size() > Resources::limits().tokens)
        fail("Expressao excede 4096 tokens.", JLErrorCode::CALC_RESOURCE);
    }
    tokens.push_back({"", s.size(), Token::End});
  }
  Tree run() {
    auto a = sum();
    if (accept("="))
      a = node(Node::Kind::Equation, "=", {a, sum()});
    if (tokens[cursor].type != Token::End)
      error("Token inesperado: " + tokens[cursor].text);
    return a;
  }
};
Value eval(const Tree &t, const std::map<std::string, Value> &vars,
           unsigned depth, std::size_t &budget) {
  if (depth > Resources::limits().depth ||
      budget++ >= Resources::limits().evaluations)
    fail("Avaliacao excede limite de recursos.", JLErrorCode::CALC_RESOURCE);
  switch (t->kind) {
  case Node::Kind::Number:
    return number(Rational::parse(t->value));
  case Node::Kind::Variable: {
    auto v = vars.find(t->value);
    if (v != vars.end())
      return v->second;
    if (t->value == "PI" || t->value == "pi")
      return number(std::complex<double>(std::acos(-1.0), 0));
    if (t->value == "E" || t->value == "e")
      return number(std::complex<double>(std::exp(1.0), 0));
    if (t->value == "i")
      return number(std::complex<double>(0, 1));
    fail("Variavel matematica ausente: " + t->value, JLErrorCode::CALC_TYPE);
  }
  case Node::Kind::Unary: {
    auto a = eval(t->children[0], vars, depth + 1, budget);
    return t->value == "+" ? a : arithmetic("-", number(Rational()), a);
  }
  case Node::Kind::Binary: {
    const auto a = eval(t->children[0], vars, depth + 1, budget);
    const auto b = eval(t->children[1], vars, depth + 1, budget);
    return arithmetic(t->value, a, b);
  }
  case Node::Kind::Call: {
    auto v = eval(t->children[0], vars, depth + 1, budget);
    if (t->value == "factorial" || t->value == "fatorial") {
      auto n = rational(v);
      if (compare(n.denominator, Integer("1")) || n.numerator.negative() ||
          compare(n.numerator, Integer("1000")) > 0)
        fail("Fatorial exige inteiro de 0 a 1000.", JLErrorCode::CALC_DOMAIN);
      Integer result("1");
      const int count = std::stoi(n.numerator.text());
      for (int i = 2; i <= count; ++i)
        result = result * Integer(std::to_string(i));
      return number(Rational(result));
    }
    const auto fn = functions().at(t->value);
    const double n = real(v);
    if (fn == "ln") {
      if (n <= 0)
        fail("Logaritmo exige real positivo.", JLErrorCode::CALC_DOMAIN);
      return number(std::complex<double>(std::log(n), 0));
    }
    if (fn == "exp")
      return number(std::complex<double>(std::exp(n), 0));
    return number(std::complex<double>(
        NativeMath::modulo()
            .executarNativo(fn, std::vector<Value>{finite(n)})
            .numero,
        0));
  }
  case Node::Kind::Equation:
    fail("Use calc.equacao para resolver igualdade.", JLErrorCode::CALC_TYPE);
  }
  fail("AST matematica invalida.", JLErrorCode::CALC_SYNTAX);
}
void trim(Polynomial &p) {
  while (p.size() > 1 && p.back().zero())
    p.pop_back();
}
Polynomial add(Polynomial a, const Polynomial &b, bool subtract = false) {
  a.resize(std::max(a.size(), b.size()));
  for (std::size_t i = 0; i < b.size(); ++i)
    a[i] = subtract ? a[i] - b[i] : a[i] + b[i];
  trim(a);
  return a;
}
Polynomial mul(const Polynomial &a, const Polynomial &b) {
  if (a.size() + b.size() > 66)
    fail("Polinomio excede grau 64.", JLErrorCode::CALC_RESOURCE);
  Polynomial c(a.size() + b.size() - 1);
  for (std::size_t i = 0; i < a.size(); ++i)
    for (std::size_t j = 0; j < b.size(); ++j)
      c[i + j] = c[i + j] + a[i] * b[j];
  trim(c);
  return c;
}
} // namespace
Tree parse(const std::string &s) {
  if (auto tree = Resources::cached(s))
    return tree;
  auto tree = Parser(s).run();
  unsigned nodes = 0;
  std::vector<std::pair<Tree, unsigned>> pending{{tree, 1}};
  while (!pending.empty()) {
    auto [current, depth] = pending.back();
    pending.pop_back();
    ++nodes;
    if (depth > Resources::limits().depth)
      fail("AST matematica excede profundidade 128.",
           JLErrorCode::CALC_RESOURCE);
    for (auto &child : current->children)
      pending.emplace_back(child, depth + 1);
  }
  Resources::remember(s, tree, nodes);
  return tree;
}
Tree expression(const Value &v) {
  if (auto e = std::dynamic_pointer_cast<Expression>(v.nativo))
    return e->tree;
  return parse(text(v));
}
Value arithmetic(const std::string &op, const Value &a, const Value &b) {
  auto an = std::dynamic_pointer_cast<Number>(a.nativo),
       bn = std::dynamic_pointer_cast<Number>(b.nativo);
  const auto exact = [](const Value &v, const std::shared_ptr<Number> &n) {
    return n ? n->isExact
             : v.tipo == ValueType::NUMBER && std::isfinite(v.numero) &&
                   std::floor(v.numero) == v.numero &&
                   std::abs(v.numero) <= 9007199254740991.0;
  };
  if (exact(a, an) && exact(b, bn)) {
    const auto x = rational(a), y = rational(b);
    if (op == "+")
      return number(x + y);
    if (op == "-")
      return number(x - y);
    if (op == "*")
      return number(x * y);
    if (op == "/")
      return number(x / y);
    if (op == "^" && compare(y.denominator, Integer("1")) == 0) {
      if (compare(y.numerator.abs(), Integer("4096")) > 0)
        fail("Potencia exata excede expoente 4096.",
             JLErrorCode::CALC_RESOURCE);
      return number(power(x, std::stoi(y.numerator.text())));
    }
  }
  const auto x = complex(a), y = complex(b);
  if (op == "+")
    return number(x + y);
  if (op == "-")
    return number(x - y);
  if (op == "*")
    return number(x * y);
  if (op == "/") {
    if (y == std::complex<double>())
      fail("Divisao por zero.", JLErrorCode::CALC_DOMAIN);
    return number(x / y);
  }
  if (op == "^" && x.imag() == 0 && y.imag() == 0 &&
      (x.real() >= 0 || y.real() == std::floor(y.real())))
    return number(std::complex<double>(std::pow(x.real(), y.real()), 0));
  if (op == "^")
    return number(std::pow(x, y));
  fail("Operador matematico desconhecido.", JLErrorCode::CALC_SYNTAX);
}
Value evaluate(const Tree &t, const std::map<std::string, Value> &v) {
  std::size_t budget = 0;
  return eval(t, v, 0, budget);
}
std::string render(const Tree &t) {
  if (t->children.empty())
    return t->value;
  if (t->kind == Node::Kind::Call)
    return t->value + "(" + render(t->children[0]) + ")";
  if (t->kind == Node::Kind::Unary)
    return t->value + "(" + render(t->children[0]) + ")";
  return "(" + render(t->children[0]) + t->value + render(t->children[1]) + ")";
}
std::set<std::string> variables(const Tree &t) {
  std::set<std::string> out;
  if (t->kind == Node::Kind::Variable && t->value != "PI" && t->value != "pi" &&
      t->value != "E" && t->value != "e" && t->value != "i")
    out.insert(t->value);
  for (const auto &c : t->children) {
    auto v = variables(c);
    out.insert(v.begin(), v.end());
  }
  return out;
}
Expression::Expression(Tree t, bool preserve, Tree domain)
    : NativeObject("CalcExpression"), tree(std::move(t)),
      originalDomain(std::move(domain)), preserveForm(preserve) {}
std::string Expression::representar() const {
  if (preserveForm)
    return Algebra::pretty(tree);
  try {
    auto vars = variables(tree);
    if (vars.size() <= 1)
      return polynomialText(
          polynomial(tree, vars.empty() ? "x" : *vars.begin()),
          vars.empty() ? "x" : *vars.begin());
  } catch (const JLRuntimeError &) {
  }
  return render(tree);
}
bool Expression::possuiPropriedade(const std::string &s) const {
  return s == "variables" || s == "variaveis" || s == "constant" ||
         s == "constante" || s == "text" || s == "texto" || s == "domain" ||
         s == "dominio";
}
Value Expression::obterPropriedade(const std::string &s) const {
  auto vars = variables(tree);
  if (originalDomain) {
    auto domain = Domain::variables(originalDomain);
    vars.insert(domain.begin(), domain.end());
  }
  if (s == "domain" || s == "dominio") {
    auto list = std::make_shared<List>();
    for (auto &constraint :
         Domain::descriptions(originalDomain ? originalDomain : tree))
      list->adicionar(Value::fromString(constraint));
    return Value::fromOwnedLista(list);
  }
  if (s == "constant" || s == "constante")
    return Value::fromBoolean(vars.empty());
  if (s == "text" || s == "texto")
    return Value::fromString(representar());
  if (s == "variables" || s == "variaveis") {
    auto list = std::make_shared<List>();
    for (auto &v : vars)
      list->adicionar(Value::fromString(v));
    return Value::fromOwnedLista(list);
  }
  return NativeObject::obterPropriedade(s);
}
Value symbolic(Tree t, bool preserveForm, Tree domain) {
  return Value::fromNative(std::make_shared<Expression>(
      std::move(t), preserveForm, std::move(domain)));
}
Tree substitute(const Tree &t, const std::map<std::string, Value> &values) {
  if (t->kind == Node::Kind::Variable) {
    auto it = values.find(t->value);
    if (it != values.end()) {
      auto r = rational(it->second);
      return parse(r.text());
    }
  }
  std::vector<Tree> children;
  for (auto &c : t->children)
    children.push_back(substitute(c, values));
  return node(t->kind, t->value, std::move(children), t->offset);
}
Polynomial polynomial(const Tree &t, const std::string &var) {
  if (t->kind == Node::Kind::Number)
    return {Rational::parse(t->value)};
  if (t->kind == Node::Kind::Variable && t->value == var)
    return {Rational(), Rational(Integer("1"))};
  if (t->kind == Node::Kind::Unary) {
    auto a = polynomial(t->children[0], var);
    if (t->value == "-")
      for (auto &v : a)
        v = Rational() - v;
    return a;
  }
  if (t->kind == Node::Kind::Binary) {
    const auto a = polynomial(t->children[0], var),
               b = polynomial(t->children[1], var);
    if (t->value == "+")
      return add(a, b);
    if (t->value == "-")
      return add(a, b, true);
    if (t->value == "*")
      return mul(a, b);
    if (t->value == "/" && b.size() == 1) {
      auto c = a;
      for (auto &v : c)
        v = v / b[0];
      return c;
    }
    if (t->value == "^" && b.size() == 1 &&
        compare(b[0].denominator, Integer("1")) == 0 &&
        !b[0].numerator.negative() &&
        compare(b[0].numerator, Integer("64")) <= 0) {
      Polynomial c{Rational(Integer("1"))};
      int n = std::stoi(b[0].numerator.text());
      while (n--)
        c = mul(c, a);
      return c;
    }
  }
  fail("Transformacao suportada apenas para polinomios univariados de grau ate "
       "64; divisores devem ser constantes nao nulas.",
       JLErrorCode::CALC_UNSUPPORTED);
}
std::string polynomialText(const Polynomial &coeff, const std::string &var) {
  std::string s;
  for (std::size_t i = coeff.size(); i-- > 0;) {
    auto c = coeff[i];
    if (c.zero())
      continue;
    bool neg = c.numerator.negative();
    if (!s.empty())
      s += neg ? " - " : " + ";
    else if (neg)
      s += "-";
    c.numerator = c.numerator.abs();
    auto value = c.text();
    if (i == 0 || compare(c.numerator, c.denominator) != 0) {
      s += (compare(c.denominator, Integer("1")) ? "(" + value + ")" : value);
      if (i)
        s += "*";
    }
    if (i) {
      s += var;
      if (i > 1)
        s += "^" + std::to_string(i);
    }
  }
  if (s.empty())
    s = "0";
  return s;
}
Tree polynomialTree(const Polynomial &coeff, const std::string &var) {
  return parse(polynomialText(coeff, var));
}
Tree simplify(const Tree &t) { return Algebra::normalize(t); }
Tree derivative(const Tree &t, const std::string &v, unsigned depth) {
  struct BudgetGuard {
    bool root;
    explicit BudgetGuard(bool active) : root(active) {
      if (root)
        derivativeBudget = 8192;
    }
    ~BudgetGuard() {
      if (root)
        derivativeBudget = -1;
    }
  } guard(depth == 0);
  if (depth > 64)
    fail("Derivada excede profundidade 64.", JLErrorCode::CALC_RESOURCE);
  auto d = [&](const Tree &c) { return derivative(c, v, depth + 1); };
  auto call = [](const std::string &n, Tree a) {
    return node(Node::Kind::Call, n, {a});
  };
  if (t->kind == Node::Kind::Number)
    return constant("0");
  if (t->kind == Node::Kind::Variable)
    return constant(t->value == v ? "1" : "0");
  if (t->kind == Node::Kind::Unary)
    return node(Node::Kind::Unary, t->value, {d(t->children[0])});
  if (t->kind == Node::Kind::Binary) {
    auto a = t->children[0], b = t->children[1];
    if (t->value == "+" || t->value == "-")
      return binary(t->value, d(a), d(b));
    if (t->value == "*")
      return binary("+", binary("*", d(a), b), binary("*", a, d(b)));
    if (t->value == "/")
      return binary("/",
                    binary("-", binary("*", d(a), b), binary("*", a, d(b))),
                    binary("^", b, constant("2")));
    if (t->value == "^" && variables(b).empty()) {
      const auto exponent = evaluate(b);
      if (auto n = std::dynamic_pointer_cast<Number>(exponent.nativo);
          n && n->isExact) {
        if (n->exact.zero())
          return constant("0");
        if (compare(n->exact, Rational(Integer("1"))) == 0)
          return d(a);
      }
      return binary(
          "*", binary("*", b, binary("^", a, binary("-", b, constant("1")))),
          d(a));
    }
    if (t->value == "^")
      return binary("*", t,
                    binary("+", binary("*", d(b), call("ln", a)),
                           binary("*", b, binary("/", d(a), a))));
  }
  if (t->kind == Node::Kind::Call) {
    auto a = t->children[0];
    Tree outer;
    if (t->value == "sin" || t->value == "seno")
      outer = call("cos", a);
    if (t->value == "cos" || t->value == "cosseno")
      outer = node(Node::Kind::Unary, "-", {call("sin", a)});
    if (t->value == "exp")
      outer = call("exp", a);
    if (t->value == "ln" || t->value == "log")
      outer = binary("/", constant("1"), a);
    if (t->value == "tan" || t->value == "tangente")
      outer = binary("/", constant("1"),
                     binary("^", call("cos", a), constant("2")));
    if (t->value == "sqrt" || t->value == "raiz")
      outer = binary("/", constant("1"),
                     binary("*", constant("2"), call("sqrt", a)));
    if (t->value == "asin" || t->value == "aseno" || t->value == "acos" ||
        t->value == "acosseno") {
      outer = binary("/", constant("1"),
                     call("sqrt", binary("-", constant("1"),
                                         binary("^", a, constant("2")))));
      if (t->value == "acos" || t->value == "acosseno")
        outer = node(Node::Kind::Unary, "-", {outer});
    }
    if (t->value == "atan" || t->value == "atangente")
      outer = binary("/", constant("1"),
                     binary("+", constant("1"), binary("^", a, constant("2"))));
    if (t->value == "abs" || t->value == "absoluto")
      outer = binary("/", a, call("abs", a));
    if (outer)
      return binary("*", outer, d(a));
  }
  fail("Derivada fora do subconjunto suportado.",
       JLErrorCode::CALC_UNSUPPORTED);
}
Value equation(const Tree &t, const Value *options) {
  return Equations::solve(t, options);
}
} // namespace Calc
