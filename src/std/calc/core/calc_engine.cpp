#include "std/calc/core/calc_engine.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
Value CalcEngine::info() const {
  auto result = std::make_shared<Object>();
  result->definir("name", Value::fromString("JLScript Calc Engine"));
  result->definir("nome", Value::fromString("JLScript Calc Engine"));
  result->definir("version", Value::fromString(version));
  result->definir("versao", Value::fromString(version));
  result->definir("initialized", Value::fromBoolean(true));
  result->definir("inicializado", Value::fromBoolean(true));
  auto modules = std::make_shared<List>();
  for (const auto *name :
       {"native_math_compatibility", "exact_numbers", "expressions",
        "polynomial_algebra_subset", "polynomial_equations", "calculus_subset",
        "exact_linear_algebra", "numerical_decompositions", "statistics",
        "probability_subset", "bounded_optimization", "units_13_dimensions",
        "finance", "modular_arithmetic"})
    modules->adicionar(Value::fromString(name));
  result->definir("modules", Value::fromOwnedLista(modules));
  result->definir("modulos", Value::fromOwnedLista(modules));
  auto capabilities = std::make_shared<List>();
  for (const auto *name :
       {"native_math_forwarding", "immutable_ast_lru",
        "configurable_bounded_resources", "exact_polynomial_normalization",
        "retained_domain_constraints", "exact_rref_lu", "householder_qr",
        "cholesky", "adaptive_simpson", "bracketed_bisection", "golden_section",
        "exact_cashflows"})
    capabilities->adicionar(Value::fromString(name));
  result->definir("capabilities", Value::fromOwnedLista(capabilities));
  result->definir("capacidades", Value::fromOwnedLista(capabilities));
  result->definir("expressionEvaluation", Value::fromBoolean(true));
  result->definir("complete", Value::fromBoolean(false));
  return Value::fromOwnedObject(result);
}
