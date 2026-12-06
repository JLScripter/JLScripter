#pragma once
#include "diagnostics/jerror.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include <complex>
#include <memory>
#include <openssl/bn.h>

namespace Calc {
[[noreturn]] void fail(const std::string &message, JLErrorCode code);
// Bounded exact integers use OpenSSL, already required by the runtime.
class Integer {
  std::unique_ptr<BIGNUM, decltype(&BN_free)> value;

public:
  explicit Integer(const std::string &text = "0");
  Integer(const Integer &other);
  Integer(Integer &&) noexcept = default;
  Integer &operator=(Integer other) noexcept;
  BIGNUM *get() const { return value.get(); }
  std::string text() const;
  bool zero() const;
  bool negative() const;
  Integer abs() const;
  Integer operator-() const;
};
Integer operator+(const Integer &, const Integer &);
Integer operator-(const Integer &, const Integer &);
Integer operator*(const Integer &, const Integer &);
Integer operator/(const Integer &, const Integer &);
Integer operator%(const Integer &, const Integer &);
Integer gcd(const Integer &, const Integer &);
int compare(const Integer &, const Integer &);
Integer integerSquareRoot(const Integer &);
Integer modulo(const Integer &, const Integer &);
Integer modularPower(const Integer &, const Integer &, const Integer &);
Integer modularInverse(const Integer &, const Integer &);

struct Rational {
  Integer numerator, denominator;
  Rational(Integer n = Integer(), Integer d = Integer("1"));
  static Rational parse(const std::string &text);
  std::string text(bool decimal = true) const;
  double real() const;
  bool zero() const { return numerator.zero(); }
};
Rational operator+(const Rational &, const Rational &);
Rational operator-(const Rational &, const Rational &);
Rational operator*(const Rational &, const Rational &);
Rational operator/(const Rational &, const Rational &);
Rational power(Rational base, int exponent);
int compare(const Rational &, const Rational &);
bool exactSquareRoot(const Rational &, Rational &result);

class Number final : public NativeObject {
public:
  Rational exact;
  std::complex<double> approximate{};
  bool isExact = true;
  explicit Number(Rational value);
  explicit Number(std::complex<double> value);
  std::string representar() const override;
  bool possuiPropriedade(const std::string &name) const override;
  Value obterPropriedade(const std::string &name) const override;
  bool threadTransferable() const override { return true; }
};
Rational rational(const Value &value);
std::complex<double> complex(const Value &value);
Value number(Rational value);
Value number(std::complex<double> value);
double real(const Value &value);
Value finite(double value);
std::string text(const Value &value);
} // namespace Calc
