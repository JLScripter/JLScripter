#include "std/calc/linear_algebra/calc_linear.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/calc/core/calc_number.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace Calc::Linear {
namespace {
using Matrix = std::vector<std::vector<Rational>>;
using RealMatrix = std::vector<std::vector<double>>;
const std::vector<Value> &list(const Value &v) {
  if (v.tipo != ValueType::LISTA || !v.lista)
    fail("Esperada lista para matriz/vetor.", JLErrorCode::CALC_TYPE);
  return v.lista->valores;
}
Matrix read(const Value &v) {
  const auto &rows = list(v);
  if (rows.empty() || rows.size() > 32)
    fail("Matriz exata deve ter 1 a 32 linhas.", JLErrorCode::CALC_RESOURCE);
  Matrix a;
  std::size_t columns = 0;
  for (auto &row : rows) {
    const auto &cells = list(row);
    if (!columns)
      columns = cells.size();
    if (columns == 0 || columns > 32 || cells.size() != columns)
      fail("Matriz deve ser retangular, com 1 a 32 colunas.",
           JLErrorCode::CALC_DOMAIN);
    std::vector<Rational> out;
    for (auto &cell : cells) {
      if (cell.tipo == ValueType::STRING)
        fail("Use calc.decimal/fracao para entradas exatas, nao strings soltas "
             "na matriz.",
             JLErrorCode::CALC_TYPE);
      out.push_back(rational(cell));
    }
    a.push_back(std::move(out));
  }
  return a;
}
RealMatrix readReal(const Value &v) {
  const auto &rows = list(v);
  if (rows.empty() || rows.size() > 128)
    fail("Matriz numerica deve ter 1 a 128 linhas.",
         JLErrorCode::CALC_RESOURCE);
  RealMatrix a;
  std::size_t columns = 0;
  for (auto &row : rows) {
    const auto &cells = list(row);
    if (!columns)
      columns = cells.size();
    if (columns == 0 || columns > 64 || cells.size() != columns)
      fail("Matriz numerica deve ser retangular com ate 64 colunas.",
           JLErrorCode::CALC_DOMAIN);
    std::vector<double> out;
    for (auto &cell : cells)
      out.push_back(real(cell));
    a.push_back(std::move(out));
  }
  return a;
}
Value vector(const std::vector<Rational> &values) {
  auto out = std::make_shared<List>();
  for (auto &v : values)
    out->adicionar(number(v));
  return Value::fromOwnedLista(out);
}
Value matrix(const Matrix &a) {
  auto out = std::make_shared<List>();
  for (auto &row : a)
    out->adicionar(vector(row));
  return Value::fromOwnedLista(out);
}
Value matrix(const RealMatrix &a) {
  auto out = std::make_shared<List>();
  for (auto &row : a) {
    auto values = std::make_shared<List>();
    for (auto v : row)
      values->adicionar(finite(v));
    out->adicionar(Value::fromOwnedLista(values));
  }
  return Value::fromOwnedLista(out);
}
Matrix identity(std::size_t n) {
  Matrix out(n, std::vector<Rational>(n));
  for (std::size_t i = 0; i < n; ++i)
    out[i][i] = Rational(Integer("1"));
  return out;
}
Rational absolute(Rational v) {
  v.numerator = v.numerator.abs();
  return v;
}
struct LU {
  Matrix lower, upper;
  std::vector<std::size_t> permutation;
  unsigned swaps = 0;
  bool singular = false;
};
LU decompose(Matrix a) {
  const auto n = a.size();
  if (a[0].size() != n)
    fail("LU/determinante/inversa exigem matriz quadrada.",
         JLErrorCode::CALC_DOMAIN);
  LU result{identity(n), std::move(a), std::vector<std::size_t>(n), 0, false};
  std::iota(result.permutation.begin(), result.permutation.end(), 0);
  for (std::size_t k = 0; k < n; ++k) {
    auto pivot = k;
    for (std::size_t i = k + 1; i < n; ++i)
      if (compare(absolute(result.upper[i][k]),
                  absolute(result.upper[pivot][k])) > 0)
        pivot = i;
    if (result.upper[pivot][k].zero()) {
      result.singular = true;
      break;
    }
    if (pivot != k) {
      std::swap(result.upper[pivot], result.upper[k]);
      std::swap(result.permutation[pivot], result.permutation[k]);
      for (std::size_t j = 0; j < k; ++j)
        std::swap(result.lower[pivot][j], result.lower[k][j]);
      ++result.swaps;
    }
    for (std::size_t i = k + 1; i < n; ++i) {
      auto factor = result.upper[i][k] / result.upper[k][k];
      result.lower[i][k] = factor;
      for (std::size_t j = k; j < n; ++j)
        result.upper[i][j] = result.upper[i][j] - factor * result.upper[k][j];
    }
  }
  return result;
}
std::vector<Rational> solveLU(const LU &lu, const std::vector<Rational> &b) {
  if (lu.singular)
    fail("Matriz singular.", JLErrorCode::CALC_DOMAIN);
  const auto n = b.size();
  std::vector<Rational> y(n), x(n);
  for (std::size_t i = 0; i < n; ++i) {
    auto value = b[lu.permutation[i]];
    for (std::size_t j = 0; j < i; ++j)
      value = value - lu.lower[i][j] * y[j];
    y[i] = value;
  }
  for (auto i = n; i-- > 0;) {
    auto value = y[i];
    for (std::size_t j = i + 1; j < n; ++j)
      value = value - lu.upper[i][j] * x[j];
    x[i] = value / lu.upper[i][i];
  }
  return x;
}
std::vector<std::size_t> rref(Matrix &a, std::size_t columns) {
  std::vector<std::size_t> pivots;
  std::size_t row = 0;
  for (std::size_t c = 0; c < columns && row < a.size(); ++c) {
    auto pivot = row;
    for (std::size_t i = row + 1; i < a.size(); ++i)
      if (compare(absolute(a[i][c]), absolute(a[pivot][c])) > 0)
        pivot = i;
    if (a[pivot][c].zero())
      continue;
    std::swap(a[pivot], a[row]);
    const auto divisor = a[row][c];
    for (std::size_t j = c; j < a[row].size(); ++j)
      a[row][j] = a[row][j] / divisor;
    for (std::size_t i = 0; i < a.size(); ++i)
      if (i != row) {
        auto factor = a[i][c];
        for (std::size_t j = c; j < a[i].size(); ++j)
          a[i][j] = a[i][j] - factor * a[row][j];
      }
    pivots.push_back(c);
    ++row;
  }
  return pivots;
}
struct QR {
  RealMatrix q, r;
  bool fullRank = true;
};
QR householder(RealMatrix a) {
  const auto m = a.size(), n = a[0].size();
  if (m < n)
    fail("QR requer linhas >= colunas.", JLErrorCode::CALC_DOMAIN);
  RealMatrix q(m, std::vector<double>(m));
  for (std::size_t i = 0; i < m; ++i)
    q[i][i] = 1;
  double scale = 0;
  for (auto &row : a)
    for (auto v : row)
      scale = std::hypot(scale, v);
  if (!std::isfinite(scale))
    fail("Norma da matriz excede a escala Real disponivel.",
         JLErrorCode::CALC_DOMAIN);
  bool fullRank = true;
  for (std::size_t k = 0; k < n; ++k) {
    std::vector<double> v;
    double length = 0;
    for (std::size_t i = k; i < m; ++i) {
      v.push_back(a[i][k]);
      length = std::hypot(length, a[i][k]);
    }
    if (length <= 1e-12 * scale) {
      fullRank = false;
      continue;
    }
    for (auto &x : v)
      x /= length;
    v[0] += std::copysign(1.0, v[0]);
    double vn = 0;
    for (auto x : v)
      vn = std::hypot(vn, x);
    for (auto &x : v)
      x /= vn;
    for (std::size_t j = k; j < n; ++j) {
      long double dot = 0;
      for (std::size_t i = k; i < m; ++i)
        dot += v[i - k] * a[i][j];
      for (std::size_t i = k; i < m; ++i)
        a[i][j] = finite(static_cast<double>(static_cast<long double>(a[i][j]) -
                                             2 * dot * v[i - k]))
                      .numero;
    }
    for (std::size_t i = 0; i < m; ++i) {
      long double dot = 0;
      for (std::size_t j = k; j < m; ++j)
        dot += q[i][j] * v[j - k];
      for (std::size_t j = k; j < m; ++j)
        q[i][j] -= 2 * static_cast<double>(dot) * v[j - k];
    }
  }
  RealMatrix thin(m, std::vector<double>(n)), r(n, std::vector<double>(n));
  for (std::size_t i = 0; i < m; ++i)
    for (std::size_t j = 0; j < n; ++j)
      thin[i][j] = q[i][j];
  for (std::size_t i = 0; i < n; ++i)
    for (std::size_t j = i; j < n; ++j)
      r[i][j] = a[i][j];
  return {std::move(thin), std::move(r), fullRank};
}
} // namespace
Value solve(const Value &input, const Value &right) {
  auto a = read(input);
  const auto &rhs = list(right);
  const auto m = a.size(), n = a[0].size();
  if (rhs.size() != m)
    fail("Vetor direito deve ter uma entrada por linha.",
         JLErrorCode::CALC_DOMAIN);
  for (std::size_t i = 0; i < m; ++i)
    a[i].push_back(rational(rhs[i]));
  const auto pivots = rref(a, n);
  bool inconsistent = false;
  for (auto &row : a) {
    bool zero = true;
    for (std::size_t j = 0; j < n; ++j)
      zero &= row[j].zero();
    if (zero && !row[n].zero())
      inconsistent = true;
  }
  auto out = std::make_shared<Object>();
  out->definir("status", Value::fromString(inconsistent         ? "inconsistent"
                                           : pivots.size() == n ? "unique"
                                                                : "infinite"));
  out->definir("rank", Value::fromNumber(pivots.size()));
  out->definir("exact", Value::fromBoolean(true));
  out->definir("method", Value::fromString("rref_exact_pivoted"));
  out->definir("solution", Value::null());
  out->definir("particular", Value::null());
  out->definir("nullspace", Value::fromOwnedLista(std::make_shared<List>()));
  if (!inconsistent) {
    std::vector<Rational> particular(n);
    for (std::size_t i = 0; i < pivots.size(); ++i)
      particular[pivots[i]] = a[i][n];
    out->definir("particular", vector(particular));
    if (pivots.size() == n)
      out->definir("solution", vector(particular));
    auto basis = std::make_shared<List>();
    for (std::size_t j = 0; j < n; ++j)
      if (std::find(pivots.begin(), pivots.end(), j) == pivots.end()) {
        std::vector<Rational> b(n);
        b[j] = Rational(Integer("1"));
        for (std::size_t i = 0; i < pivots.size(); ++i)
          b[pivots[i]] = Rational() - a[i][j];
        basis->adicionar(vector(b));
      }
    out->definir("nullspace", Value::fromOwnedLista(basis));
  }
  return Value::fromOwnedObject(out);
}
Value rank(const Value &v) {
  auto a = read(v);
  return Value::fromNumber(rref(a, a[0].size()).size());
}
Value determinant(const Value &v) {
  auto data = decompose(read(v));
  if (data.singular)
    return number(Rational());
  Rational d(Integer(data.swaps % 2 ? "-1" : "1"));
  for (std::size_t i = 0; i < data.upper.size(); ++i)
    d = d * data.upper[i][i];
  return number(d);
}
Value inverse(const Value &v) {
  auto data = decompose(read(v));
  if (data.singular)
    fail("Matriz singular.", JLErrorCode::CALC_DOMAIN);
  auto out = identity(data.upper.size());
  for (std::size_t j = 0; j < out.size(); ++j) {
    std::vector<Rational> b(out.size());
    b[j] = Rational(Integer("1"));
    auto column = solveLU(data, b);
    for (std::size_t i = 0; i < out.size(); ++i)
      out[i][j] = column[i];
  }
  return matrix(out);
}
Value lu(const Value &v) {
  auto data = decompose(read(v));
  if (data.singular)
    fail("LU singular: use posto/resolver para classificar o sistema.",
         JLErrorCode::CALC_DOMAIN);
  auto out = std::make_shared<Object>();
  out->definir("L", matrix(data.lower));
  out->definir("U", matrix(data.upper));
  auto p = std::make_shared<List>();
  for (auto i : data.permutation)
    p->adicionar(Value::fromNumber(i));
  out->definir("permutation", Value::fromOwnedLista(p));
  out->definir("exact", Value::fromBoolean(true));
  out->definir("method", Value::fromString("lu_partial_pivoting_exact"));
  return Value::fromOwnedObject(out);
}
Value qr(const Value &v) {
  auto data = householder(readReal(v));
  auto out = std::make_shared<Object>();
  out->definir("Q", matrix(data.q));
  out->definir("R", matrix(data.r));
  out->definir("fullColumnRank", Value::fromBoolean(data.fullRank));
  out->definir("exact", Value::fromBoolean(false));
  out->definir("method", Value::fromString("householder_qr"));
  return Value::fromOwnedObject(out);
}
Value cholesky(const Value &v) {
  auto a = readReal(v);
  const auto n = a.size();
  if (a[0].size() != n || n > 64)
    fail("Cholesky requer matriz quadrada ate 64.", JLErrorCode::CALC_DOMAIN);
  double scale = 0;
  for (auto &row : a)
    for (auto x : row)
      scale = std::max(scale, std::abs(x));
  if (scale == 0)
    fail("Matriz nula nao e positiva definida.", JLErrorCode::CALC_DOMAIN);
  for (std::size_t i = 0; i < n; ++i)
    for (std::size_t j = 0; j < i; ++j)
      if (std::abs(a[i][j] - a[j][i]) > 1e-12 * scale)
        fail("Cholesky requer simetria real.", JLErrorCode::CALC_DOMAIN);
  RealMatrix lower(n, std::vector<double>(n));
  for (std::size_t i = 0; i < n; ++i)
    for (std::size_t j = 0; j <= i; ++j) {
      long double value = a[i][j];
      for (std::size_t k = 0; k < j; ++k)
        value -= static_cast<long double>(lower[i][k]) * lower[j][k];
      if (i == j) {
        if (value <= 1e-14 * scale)
          fail("Matriz nao e positiva definida dentro da tolerancia.",
               JLErrorCode::CALC_DOMAIN);
        lower[i][j] = std::sqrt(static_cast<double>(value));
      } else
        lower[i][j] = static_cast<double>(value) / lower[j][j];
    }
  auto out = std::make_shared<Object>();
  out->definir("L", matrix(lower));
  out->definir("exact", Value::fromBoolean(false));
  out->definir("method", Value::fromString("cholesky_real"));
  return Value::fromOwnedObject(out);
}
Value multiply(const Value &left, const Value &right) {
  auto a = read(left), b = read(right);
  if (a[0].size() != b.size())
    fail("Dimensoes incompativeis no produto matricial.",
         JLErrorCode::CALC_DOMAIN);
  Matrix out(a.size(), std::vector<Rational>(b[0].size()));
  for (std::size_t i = 0; i < a.size(); ++i)
    for (std::size_t k = 0; k < b.size(); ++k)
      for (std::size_t j = 0; j < b[0].size(); ++j)
        out[i][j] = out[i][j] + a[i][k] * b[k][j];
  return matrix(out);
}
Value transpose(const Value &v) {
  auto a = read(v);
  Matrix out(a[0].size(), std::vector<Rational>(a.size()));
  for (std::size_t i = 0; i < a.size(); ++i)
    for (std::size_t j = 0; j < a[i].size(); ++j)
      out[j][i] = a[i][j];
  return matrix(out);
}
Value norm(const Value &v) {
  auto a = readReal(v);
  double result = 0;
  for (auto &row : a)
    for (auto x : row)
      result = std::hypot(result, x);
  return number(std::complex<double>(result, 0));
}
std::vector<double> leastSquares(const RealMatrix &a,
                                 const std::vector<double> &right) {
  if (a.empty() || a[0].empty() || a.size() > 128 || a[0].size() > 64 ||
      right.size() != a.size())
    fail("Dimensoes/limites invalidos para minimos quadrados.",
         JLErrorCode::CALC_DOMAIN);
  for (const auto &row : a)
    if (row.size() != a[0].size() ||
        std::any_of(row.begin(), row.end(),
                    [](double x) { return !std::isfinite(x); }))
      fail("Dados nao finitos ou matriz irregular no ajuste.",
           JLErrorCode::CALC_DOMAIN);
  if (std::any_of(right.begin(), right.end(),
                  [](double x) { return !std::isfinite(x); }))
    fail("Vetor de ajuste contem valor nao finito.", JLErrorCode::CALC_DOMAIN);
  const auto data = householder(a);
  if (!data.fullRank)
    fail("Ajuste com colunas dependentes ou mal condicionadas.",
         JLErrorCode::CALC_DOMAIN);
  const auto m = a.size(), n = a[0].size();
  std::vector<double> x(n), y(n);
  for (std::size_t j = 0; j < n; ++j) {
    long double sum = 0;
    for (std::size_t i = 0; i < m; ++i)
      sum += static_cast<long double>(data.q[i][j]) * right[i];
    y[j] = static_cast<double>(sum);
  }
  for (auto i = n; i-- > 0;) {
    long double sum = y[i];
    for (std::size_t j = i + 1; j < n; ++j)
      sum -= static_cast<long double>(data.r[i][j]) * x[j];
    x[i] = static_cast<double>(sum) / data.r[i][i];
    if (!std::isfinite(x[i]))
      fail("Ajuste excede Real.", JLErrorCode::CALC_DOMAIN);
  }
  return x;
}
} // namespace Calc::Linear
