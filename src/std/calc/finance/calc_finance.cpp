#include "std/calc/finance/calc_finance.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/core/calc_number.hpp"
#include "std/calc/numerical/calc_numerical.hpp"
#include <algorithm>
#include <cmath>

namespace Calc::Finance {
namespace {
struct Input {
  Rational capital, rate;
  unsigned periods;
};
const Object &object(const Value &value) {
  if (value.tipo != ValueType::OBJECT || !value.objeto)
    fail("Opcoes financeiras devem ser objeto.", JLErrorCode::CALC_TYPE);
  return *value.objeto;
}
Value field(const Object &o, const char *pt, const char *en) {
  if (o.existe(pt))
    return o.obter(pt);
  if (o.existe(en))
    return o.obter(en);
  fail(std::string("Campo financeiro ausente: ") + pt, JLErrorCode::CALC_TYPE);
}
Input input(const Value &v, bool present) {
  const auto &o = object(v);
  for (auto &[key, value] : o.itens()) {
    (void)value;
    if (key != "capital" && key != "principal" && key != "montante" &&
        key != "amount" && key != "taxa" && key != "rate" &&
        key != "periodos" && key != "periods")
      fail("Campo financeiro desconhecido: " + key, JLErrorCode::CALC_TYPE);
  }
  auto p = rational(field(o, present ? "montante" : "capital",
                          present ? "amount" : "principal")),
       r = rational(field(o, "taxa", "rate")),
       n = rational(field(o, "periodos", "periods"));
  if (p.numerator.negative() || compare(r, Rational(Integer("-1"))) <= 0)
    fail("Capital nao negativo e taxa por periodo > -1 exigidos.",
         JLErrorCode::CALC_DOMAIN);
  if (compare(n.denominator, Integer("1")) || n.numerator.negative() ||
      compare(n.numerator, Integer("1200")) > 0)
    fail("Periodos devem ser inteiros entre 0 e 1200.",
         JLErrorCode::CALC_DOMAIN);
  return {p, r, static_cast<unsigned>(std::stoul(n.numerator.text()))};
}
std::vector<Rational> flows(const Value &v) {
  if (v.tipo != ValueType::LISTA || !v.lista || v.lista->valores.empty() ||
      v.lista->valores.size() > 1201)
    fail("Fluxo requer 1 a 1201 valores exatos em periodos uniformes.",
         JLErrorCode::CALC_TYPE);
  std::vector<Rational> out;
  for (auto &value : v.lista->valores)
    out.push_back(rational(value));
  return out;
}
Rational money(const Rational &value) {
  auto cents = value * Rational(Integer("100"));
  auto integer = (cents.numerator * Integer("2") + cents.denominator) /
                 (cents.denominator * Integer("2"));
  return Rational(integer, Integer("100"));
}
} // namespace
Value future(const Value &options, bool simple) {
  auto p = input(options, false);
  if (!p.periods)
    return number(p.capital);
  return number(p.capital *
                (simple
                     ? Rational(Integer("1")) +
                           p.rate * Rational(Integer(std::to_string(p.periods)))
                     : power(Rational(Integer("1")) + p.rate,
                             static_cast<int>(p.periods))));
}
Value present(const Value &options) {
  auto p = input(options, true);
  if (!p.periods)
    return number(p.capital);
  return number(p.capital / power(Rational(Integer("1")) + p.rate,
                                  static_cast<int>(p.periods)));
}
Value npv(const Value &values, const Value &rate) {
  auto cash = flows(values);
  auto r = rational(rate);
  if (compare(r, Rational(Integer("-1"))) <= 0)
    fail("Taxa de VPL deve ser > -1 por periodo.", JLErrorCode::CALC_DOMAIN);
  Rational total, discount(Integer("1"));
  for (std::size_t i = 0; i < cash.size(); ++i) {
    total = total + cash[i] / discount;
    if (i + 1 < cash.size())
      discount = discount * (Rational(Integer("1")) + r);
  }
  return number(total);
}
Value irr(const Value &values, const Value *options) {
  auto cash = flows(values);
  if (cash.size() < 2 || !cash[0].numerator.negative())
    fail("TIR desta etapa exige fluxo convencional: saida inicial negativa, "
         "entradas futuras nao negativas.",
         JLErrorCode::CALC_DOMAIN);
  bool positive = false;
  for (std::size_t i = 1; i < cash.size(); ++i) {
    if (cash[i].numerator.negative())
      fail("TIR com multiplas mudancas de sinal nao e certificada nesta etapa.",
           JLErrorCode::CALC_UNSUPPORTED);
    positive |= !cash[i].zero();
  }
  if (!positive)
    fail("TIR exige entrada futura positiva.", JLErrorCode::CALC_DOMAIN);
  while (cash.size() > 1 && cash.back().zero())
    cash.pop_back();
  double low = -0.99, high = 10, tolerance = 1e-10;
  unsigned iterations = 512;
  if (options)
    for (auto &[key, v] : object(*options).itens()) {
      if (key == "inicio" || key == "start")
        low = real(v);
      else if (key == "fim" || key == "end")
        high = real(v);
      else if (key == "tolerance" || key == "tolerancia")
        tolerance = real(v);
      else if (key == "iterations" || key == "iteracoes") {
        auto n = real(v);
        if (n < 1 || n > 10000 || n != std::floor(n))
          fail("Iteracoes TIR fora de 1..10000.", JLErrorCode::CALC_DOMAIN);
        iterations = static_cast<unsigned>(n);
      } else
        fail("Opcao TIR desconhecida.", JLErrorCode::CALC_TYPE);
    }
  if (low <= -1 || high > 1e6 || low >= high || tolerance <= 0 || tolerance > 1)
    fail("Intervalo/tolerancia invalido para TIR.", JLErrorCode::CALC_DOMAIN);
  std::vector<double> data;
  double scale = 0;
  for (auto &c : cash) {
    auto x = c.real();
    data.push_back(x);
    scale = std::max(scale, std::abs(x));
  }
  for (auto &c : data) {
    const auto previous = c;
    c /= scale;
    if (previous != 0 && c == 0)
      fail("Escala relativa dos fluxos perde precisao Real.",
           JLErrorCode::CALC_DOMAIN);
  }
  const auto function = [data](double rate) {
    const double factor = 1 + rate;
    long double total = 0;
    if (factor < 1) {
      for (auto c : data)
        total = total * factor + c;
    } else {
      for (auto i = data.size(); i-- > 0;)
        total = total / factor + data[i];
    }
    return finite(static_cast<double>(total)).numero;
  };
  const auto answer =
      Numerical::bisect(function, low, high, tolerance, tolerance, iterations);
  auto out = std::make_shared<Object>();
  out->definir("rate", finite(answer.point));
  out->definir("taxa", finite(answer.point));
  out->definir("iterations", Value::fromNumber(answer.iterations));
  out->definir("normalizedResidual", finite(answer.value));
  out->definir("converged", Value::fromBoolean(true));
  out->definir("exact", Value::fromBoolean(false));
  out->definir("method", Value::fromString("bisection_conventional_cashflow"));
  out->definir("periodicity",
               Value::fromString(
                   "rate per uniform supplied period; first cash flow at t=0"));
  return Value::fromOwnedObject(out);
}
Value schedule(const Value &options, bool sac) {
  auto p = input(options, false);
  if (p.periods == 0 || p.rate.numerator.negative())
    fail("PRICE/SAC exigem periodos positivos e taxa >= 0.",
         JLErrorCode::CALC_DOMAIN);
  const auto cents = p.capital * Rational(Integer("100"));
  if (compare(cents.denominator, Integer("1")))
    fail("Capital deve ter centavos exatos; nao ha arredondamento de entrada "
         "implicito.",
         JLErrorCode::CALC_DOMAIN);
  const auto one = Rational(Integer("1")),
             n = Rational(Integer(std::to_string(p.periods)));
  Rational fixed;
  if (sac || p.rate.zero())
    fixed = money(p.capital / n);
  else
    fixed = money(p.capital * p.rate /
                  (one - power(one + p.rate, -static_cast<int>(p.periods))));
  auto rows = std::make_shared<List>();
  auto balance = p.capital;
  Rational totalInterest, totalPayments;
  for (unsigned i = 1; i <= p.periods; ++i) {
    const auto interest = money(balance * p.rate);
    auto amortization = sac || p.rate.zero() ? fixed : fixed - interest;
    if (i == p.periods || compare(amortization, balance) > 0)
      amortization = balance;
    if (amortization.numerator.negative())
      fail("Prestacao arredondada insuficiente para amortizar.",
           JLErrorCode::CALC_DOMAIN);
    const auto payment = amortization + interest;
    balance = balance - amortization;
    totalInterest = totalInterest + interest;
    totalPayments = totalPayments + payment;
    auto row = std::make_shared<Object>();
    row->definir("period", Value::fromNumber(i));
    row->definir("interest", number(interest));
    row->definir("amortization", number(amortization));
    row->definir("payment", number(payment));
    row->definir("balance", number(balance));
    rows->adicionar(Value::fromOwnedObject(row));
  }
  auto out = std::make_shared<Object>();
  out->definir("rows", Value::fromOwnedLista(rows));
  out->definir("totalInterest", number(totalInterest));
  out->definir("totalPayments", number(totalPayments));
  out->definir("balance", number(balance));
  out->definir("exact", Value::fromBoolean(true));
  out->definir("rounding",
               Value::fromString("half-up to cents each interest/payment; last "
                                 "amortization adjusted"));
  out->definir("timing", Value::fromString("end of each supplied period"));
  out->definir("method", Value::fromString(sac ? "SAC" : "PRICE"));
  return Value::fromOwnedObject(out);
}
} // namespace Calc::Finance
