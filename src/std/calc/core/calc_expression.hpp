#pragma once
#include "std/calc/core/calc_number.hpp"
#include <map>
#include <set>
namespace Calc {
struct Node;
using Tree = std::shared_ptr<const Node>;
struct Node {
  enum class Kind { Number, Variable, Unary, Binary, Call, Equation };
  Kind kind;
  std::string value;
  std::vector<Tree> children;
  std::size_t offset = 0;
};
Tree parse(const std::string &source);
Tree expression(const Value &value);
std::string render(const Tree &tree);
std::set<std::string> variables(const Tree &tree);
Value evaluate(const Tree &tree,
               const std::map<std::string, Value> &values = {});
Value arithmetic(const std::string &op, const Value &a, const Value &b);
class Expression final : public NativeObject {
public:
  Tree tree;
  Tree originalDomain;
  bool preserveForm = false;
  explicit Expression(Tree value, bool preserve = false, Tree domain = {});
  std::string representar() const override;
  bool possuiPropriedade(const std::string &name) const override;
  Value obterPropriedade(const std::string &name) const override;
  bool threadTransferable() const override { return true; }
};
Value symbolic(Tree tree, bool preserveForm = false, Tree domain = {});
Tree substitute(const Tree &tree, const std::map<std::string, Value> &values);
using Polynomial = std::vector<Rational>;
Polynomial polynomial(const Tree &tree, const std::string &variable);
std::string polynomialText(const Polynomial &coefficients,
                           const std::string &variable);
Tree polynomialTree(const Polynomial &coefficients,
                    const std::string &variable);
Tree simplify(const Tree &tree);
Tree derivative(const Tree &tree, const std::string &variable,
                unsigned depth = 0);
Value equation(const Tree &tree, const Value *options = nullptr);
} // namespace Calc
