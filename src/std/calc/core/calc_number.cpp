#include "std/calc/core/calc_number.hpp"
#include "diagnostics/runtime_error.hpp"
#include "std/calc/core/calc_resources.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Calc {
namespace {
using Context = std::unique_ptr<BN_CTX, decltype(&BN_CTX_free)>;
Context context() {
  Context ctx(BN_CTX_new(), BN_CTX_free);
  if (!ctx)
    throw std::bad_alloc();
  return ctx;
}
void checked(int result, const Integer &value) {
  if (!result)
    throw std::bad_alloc();
  if (BN_num_bits(value.get()) >
      static_cast<int>(Resources::limits().integerBits))
    fail("Limite configurado de bits por inteiro excedido.",
         JLErrorCode::CALC_RESOURCE);
}
} // namespace
[[noreturn]] void fail(const std::string &message, JLErrorCode code) {
  throw JLRuntimeError(code, "CalcError: " + message, "calc");
}
Integer::Integer(const std::string &s) : value(nullptr, BN_free) {
  if (s.empty() || s.size() > 4934 ||
      !std::all_of(s.begin() + (s[0] == '-' ? 1 : 0), s.end(),
                   [](unsigned char c) { return std::isdigit(c); }) ||
      s == "-")
    fail("Inteiro textual invalido ou maior que 4933 digitos.",
         JLErrorCode::CALC_RESOURCE);
  BIGNUM *raw = nullptr;
  const auto count = BN_dec2bn(&raw, s.c_str());
  value.reset(raw);
  if (count != static_cast<int>(s.size()) || !raw)
    fail("Inteiro invalido.", JLErrorCode::CALC_SYNTAX);
  checked(1, *this);
}
Integer::Integer(const Integer &other) : value(BN_dup(other.get()), BN_free) {
  if (!value)
    throw std::bad_alloc();
}
Integer &Integer::operator=(Integer other) noexcept {
  value.swap(other.value);
  return *this;
}
std::string Integer::text() const {
  char *raw = BN_bn2dec(get());
  if (!raw)
    throw std::bad_alloc();
  std::string s(raw);
  OPENSSL_free(raw);
  return s;
}
bool Integer::zero() const { return BN_is_zero(get()); }
bool Integer::negative() const { return BN_is_negative(get()); }
Integer Integer::abs() const {
  Integer r(*this);
  BN_set_negative(r.get(), 0);
  return r;
}
Integer Integer::operator-() const {
  Integer r(*this);
  BN_set_negative(r.get(), !negative());
  return r;
}
Integer operator+(const Integer &a, const Integer &b) {
  Integer r;
  checked(BN_add(r.get(), a.get(), b.get()), r);
  return r;
}
Integer operator-(const Integer &a, const Integer &b) { return a + -b; }
Integer operator*(const Integer &a, const Integer &b) {
  auto ctx = context();
  Integer r;
  checked(BN_mul(r.get(), a.get(), b.get(), ctx.get()), r);
  return r;
}
Integer operator/(const Integer &a, const Integer &b) {
  if (b.zero())
    fail("Divisao por zero.", JLErrorCode::CALC_DOMAIN);
  auto ctx = context();
  Integer r;
  checked(BN_div(r.get(), nullptr, a.get(), b.get(), ctx.get()), r);
  return r;
}
Integer operator%(const Integer &a, const Integer &b) {
  if (b.zero())
    fail("Modulo zero.", JLErrorCode::CALC_DOMAIN);
  auto ctx = context();
  Integer r;
  checked(BN_div(nullptr, r.get(), a.get(), b.get(), ctx.get()), r);
  return r;
}
Integer gcd(const Integer &a, const Integer &b) {
  auto ctx = context();
  Integer r;
  checked(BN_gcd(r.get(), a.get(), b.get(), ctx.get()), r);
  return r;
}
Integer modulo(const Integer &a, const Integer &m) {
  if (m.negative() || m.zero())
    fail("Modulo inteiro deve ser positivo.", JLErrorCode::CALC_DOMAIN);
  auto ctx = context();
  Integer r;
  checked(BN_nnmod(r.get(), a.get(), m.get(), ctx.get()), r);
  return r;
}
Integer modularPower(const Integer &a, const Integer &e, const Integer &m) {
  if (e.negative())
    fail("Expoente modular deve ser nao negativo.", JLErrorCode::CALC_DOMAIN);
  if (BN_num_bits(m.get()) > 4096 || BN_num_bits(e.get()) > 4096)
    fail("Potencia modular limita modulo e expoente a 4096 bits.",
         JLErrorCode::CALC_RESOURCE);
  auto base = modulo(a, m);
  auto ctx = context();
  Integer r;
  checked(BN_mod_exp(r.get(), base.get(), e.get(), m.get(), ctx.get()), r);
  return r;
}
Integer modularInverse(const Integer &a, const Integer &m) {
  if (compare(m, Integer("1")) <= 0)
    fail("Inverso modular exige modulo > 1.", JLErrorCode::CALC_DOMAIN);
  auto base = modulo(a, m);
  if (compare(gcd(base, m), Integer("1")))
    fail("Inverso modular inexistente: operandos nao coprimos.",
         JLErrorCode::CALC_DOMAIN);
  auto ctx = context();
  Integer r;
  checked(BN_mod_inverse(r.get(), base.get(), m.get(), ctx.get()) != nullptr,
          r);
  return r;
}
int compare(const Integer &a, const Integer &b) {
  return BN_cmp(a.get(), b.get());
}
Integer integerSquareRoot(const Integer &n) {
  if (n.negative())
    fail("Raiz inteira exige valor nao negativo.", JLErrorCode::CALC_DOMAIN);
  if (n.zero())
    return Integer();
  Integer x;
  checked(BN_set_bit(x.get(), (BN_num_bits(n.get()) + 1) / 2), x);
  const Integer two("2");
  for (;;) {
    auto y = (x + n / x) / two;
    if (compare(y, x) >= 0)
      return x;
    x = std::move(y);
  }
}
Rational::Rational(Integer n, Integer d)
    : numerator(std::move(n)), denominator(std::move(d)) {
  if (denominator.zero())
    fail("Divisao por zero.", JLErrorCode::CALC_DOMAIN);
  if (denominator.negative()) {
    numerator = -numerator;
    denominator = -denominator;
  }
  const auto divisor = gcd(numerator, denominator);
  numerator = numerator / divisor;
  denominator = denominator / divisor;
}
Rational Rational::parse(const std::string &s) {
  if (s.size() > 5000)
    fail("Numero excede limite textual.", JLErrorCode::CALC_RESOURCE);
  std::size_t pos = 0;
  bool negative = false;
  if (pos < s.size() && (s[pos] == '+' || s[pos] == '-'))
    negative = s[pos++] == '-';
  std::string digits;
  int scale = 0;
  bool dot = false;
  while (pos < s.size() &&
         (std::isdigit(static_cast<unsigned char>(s[pos])) || s[pos] == '.')) {
    if (s[pos] == '.') {
      if (dot)
        fail("Numero com dois pontos decimais.", JLErrorCode::CALC_SYNTAX);
      dot = true;
    } else {
      digits += s[pos];
      if (dot)
        ++scale;
    }
    ++pos;
  }
  if (digits.empty())
    fail("Numero sem digitos.", JLErrorCode::CALC_SYNTAX);
  if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
    ++pos;
    bool minus = false;
    if (pos < s.size() && (s[pos] == '+' || s[pos] == '-'))
      minus = s[pos++] == '-';
    int exp = 0;
    auto start = pos;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
      exp = exp * 10 + s[pos++] - '0';
      if (exp > 8192)
        fail("Expoente excessivo.", JLErrorCode::CALC_RESOURCE);
    }
    if (pos == start)
      fail("Expoente incompleto.", JLErrorCode::CALC_SYNTAX);
    scale -= minus ? -exp : exp;
  }
  if (pos != s.size())
    fail("Numero textual invalido.", JLErrorCode::CALC_SYNTAX);
  if (std::abs(scale) > 4096)
    fail("Escala decimal excede 4096.", JLErrorCode::CALC_RESOURCE);
  Integer n((negative ? "-" : "") + digits),
      factor("1" + std::string(static_cast<std::size_t>(std::abs(scale)), '0'));
  return scale >= 0 ? Rational(n, factor) : Rational(n * factor);
}

std::string Rational::text(bool decimal) const {
  if (compare(denominator, Integer("1")) == 0)
    return numerator.text();
  if (decimal) {
    Integer rest = denominator;
    int twos = 0, fives = 0;
    while ((rest % Integer("2")).zero()) {
      rest = rest / Integer("2");
      ++twos;
    }
    while ((rest % Integer("5")).zero()) {
      rest = rest / Integer("5");
      ++fives;
    }
    const int scale = std::max(twos, fives);
    if (compare(rest, Integer("1")) == 0 && scale <= 4096) {
      Integer digits = numerator.abs();
      for (int i = twos; i < scale; ++i)
        digits = digits * Integer("2");
      for (int i = fives; i < scale; ++i)
        digits = digits * Integer("5");
      std::string s = digits.text();
      if (s.size() <= static_cast<std::size_t>(scale))
        s.insert(0, scale + 1 - s.size(), '0');
      s.insert(s.size() - scale, 1, '.');
      return (numerator.negative() ? "-" : "") + s;
    }
  }
  return numerator.text() + "/" + denominator.text();
}
double Rational::real() const {
  // Avoid inf/inf for large rational components: scale top significant digits.
  const auto n = numerator.abs().text(), d = denominator.text();
  const auto ns = n.substr(0, 16), ds = d.substr(0, 16);
  const double result =
      (numerator.negative() ? -1 : 1) * std::stod(ns) / std::stod(ds) *
      std::pow(10.0, static_cast<double>(n.size() - ns.size()) -
                         static_cast<double>(d.size() - ds.size()));
  if (!std::isfinite(result) || (result == 0 && !zero()))
    fail("Conversao aproximada fora do intervalo Real.",
         JLErrorCode::CALC_DOMAIN);
  return result;
}
Rational operator+(const Rational &a, const Rational &b) {
  const auto common = gcd(a.denominator, b.denominator);
  const auto left = a.denominator / common, right = b.denominator / common;
  const auto numerator = a.numerator * right + b.numerator * left;
  const auto cancel = gcd(numerator, common);
  return {numerator / cancel, left * (b.denominator / cancel)};
}
Rational operator-(const Rational &a, const Rational &b) {
  return a + Rational(-b.numerator, b.denominator);
}
Rational operator*(const Rational &a, const Rational &b) {
  const auto first = gcd(a.numerator, b.denominator),
             second = gcd(b.numerator, a.denominator);
  return {(a.numerator / first) * (b.numerator / second),
          (a.denominator / second) * (b.denominator / first)};
}
Rational operator/(const Rational &a, const Rational &b) {
  if (b.zero())
    fail("Divisao por zero.", JLErrorCode::CALC_DOMAIN);
  return a * Rational(b.denominator, b.numerator);
}
int compare(const Rational &a, const Rational &b) {
  if (a.numerator.negative() != b.numerator.negative())
    return a.numerator.negative() ? -1 : 1;
  auto an = a.numerator.abs(), ad = a.denominator, bn = b.numerator.abs(),
       bd = b.denominator;
  int sign = a.numerator.negative() ? -1 : 1;
  for (;;) { // Continued fractions avoid overflowing cross-products.
    const auto comparison = compare(an / ad, bn / bd);
    if (comparison)
      return sign * (comparison < 0 ? -1 : 1);
    auto ar = an % ad, br = bn % bd;
    if (ar.zero() || br.zero())
      return sign * (ar.zero() ? br.zero() ? 0 : -1 : 1);
    an = std::move(ad);
    ad = std::move(ar);
    bn = std::move(bd);
    bd = std::move(br);
    sign = -sign;
  }
}
bool exactSquareRoot(const Rational &value, Rational &result) {
  if (value.numerator.negative())
    return false;
  const auto n = integerSquareRoot(value.numerator),
             d = integerSquareRoot(value.denominator);
  if (compare(n * n, value.numerator) || compare(d * d, value.denominator))
    return false;
  result = Rational(n, d);
  return true;
}
Rational power(Rational base, int exponent) {
  if (std::abs(static_cast<long long>(exponent)) > 4096)
    fail("Potencia excede 4096.", JLErrorCode::CALC_RESOURCE);
  if (exponent < 0) {
    base = Rational(base.denominator, base.numerator);
    exponent = -exponent;
  }
  Rational r(Integer("1"));
  while (exponent) {
    if (exponent & 1)
      r = r * base;
    exponent >>= 1;
    if (exponent)
      base = base * base;
  }
  return r;
}
Number::Number(Rational r) : NativeObject("CalcNumber"), exact(std::move(r)) {}
Number::Number(std::complex<double> v)
    : NativeObject("CalcNumber"), approximate(v), isExact(false) {
  if (!std::isfinite(v.real()) || !std::isfinite(v.imag()))
    fail("Resultado nao finito.", JLErrorCode::CALC_DOMAIN);
}
std::string Number::representar() const {
  if (isExact)
    return exact.text();
  std::ostringstream s;
  s << std::setprecision(15) << approximate.real();
  if (approximate.imag() != 0)
    s << (approximate.imag() < 0 ? "" : "+") << approximate.imag() << "i";
  return s.str();
}
bool Number::possuiPropriedade(const std::string &s) const {
  return s == "exato" || s == "exact" || s == "real" || s == "imaginario" ||
         s == "imaginary" || s == "texto" || s == "text";
}
Value Number::obterPropriedade(const std::string &s) const {
  if (s == "exact" || s == "exato")
    return Value::fromBoolean(isExact);
  if (s == "text" || s == "texto")
    return Value::fromString(representar());
  if (s == "real")
    return Value::fromNumber(isExact ? exact.real() : approximate.real());
  if (s == "imaginary" || s == "imaginario")
    return Value::fromNumber(isExact ? 0 : approximate.imag());
  return NativeObject::obterPropriedade(s);
}
std::string text(const Value &v) {
  if (v.tipo != ValueType::STRING)
    fail("Esperado texto.", JLErrorCode::CALC_TYPE);
  return v.texto;
}
Rational rational(const Value &v) {
  if (auto n = std::dynamic_pointer_cast<Number>(v.nativo)) {
    if (n->isExact)
      return n->exact;
    fail("Valor aproximado nao e racional exato.", JLErrorCode::CALC_TYPE);
  }
  if (v.tipo == ValueType::STRING)
    return Rational::parse(v.texto);
  if (v.tipo == ValueType::NUMBER && std::isfinite(v.numero) &&
      v.numero == std::floor(v.numero) &&
      std::abs(v.numero) <= 9007199254740991.0) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(0) << v.numero;
    return Rational::parse(s.str());
  }
  fail("Precisao exata exige inteiro seguro, decimal textual ou CalcNumber "
       "exato.",
       JLErrorCode::CALC_TYPE);
}
std::complex<double> complex(const Value &v) {
  if (auto n = std::dynamic_pointer_cast<Number>(v.nativo))
    return n->isExact ? std::complex<double>(n->exact.real(), 0)
                      : n->approximate;
  if (v.tipo == ValueType::NUMBER && std::isfinite(v.numero))
    return {v.numero, 0};
  fail("Esperado numero finito ou CalcNumber.", JLErrorCode::CALC_TYPE);
}
double real(const Value &v) {
  auto c = complex(v);
  if (c.imag() != 0)
    fail("Esperado numero real.", JLErrorCode::CALC_TYPE);
  return c.real();
}
Value finite(double v) {
  if (!std::isfinite(v))
    fail("Resultado fora do dominio finito.", JLErrorCode::CALC_DOMAIN);
  return Value::fromNumber(v);
}
Value number(Rational v) {
  return Value::fromNative(std::make_shared<Number>(std::move(v)));
}
Value number(std::complex<double> v) {
  return Value::fromNative(std::make_shared<Number>(v));
}
} // namespace Calc
