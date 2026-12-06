#include "std/database/sql_integer.hpp"
#include "std/common/module_utils.hpp"
#include <charconv>
#include <cmath>
namespace {
constexpr std::int64_t safe = 9007199254740991LL;
}
std::string SqlInteger::representar() const { return std::to_string(value); }
std::string SqlInteger::paraJson() const {
  return "{\"$int64\":\"" + representar() + "\"}";
}
std::int64_t SqlInteger::parse(const Value &input) {
  if (input.tipo == ValueType::NATIVE_OBJECT)
    if (const auto result = std::dynamic_pointer_cast<SqlInteger>(input.nativo))
      return result->value;
  if (input.tipo == ValueType::NUMBER && std::isfinite(input.numero) &&
      std::floor(input.numero) == input.numero && input.numero >= -safe &&
      input.numero <= safe)
    return static_cast<std::int64_t>(input.numero);
  if (input.tipo == ValueType::STRING && !input.texto.empty() &&
      input.texto.size() <= 20) {
    std::int64_t value = 0;
    const auto p = std::from_chars(
        input.texto.data(), input.texto.data() + input.texto.size(), value);
    if (p.ec == std::errc{} && p.ptr == input.texto.data() + input.texto.size())
      return value;
  }
  throw JLRuntimeError(JLErrorCode::ARGUMENT,
                       "SqlIntegerError: use texto decimal int64, "
                       "database.int64 ou NUMBER inteiro seguro.",
                       "database.int64");
}
Value sqlInteger(std::int64_t value) {
  return value >= -safe && value <= safe
             ? Value::fromNumber(static_cast<double>(value))
             : Value::fromNative(std::make_shared<SqlInteger>(value));
}
bool SqlInteger::possuiMetodo(const std::string &name) const {
  return name == "toString" || name == "paraTexto" || name == "toNumber" ||
         name == "paraNumero" || name == "equals" || name == "igual" ||
         name == "compare" || name == "comparar";
}
Value SqlInteger::executarMetodo(const std::string &name,
                                 const std::vector<Value> &args) {
  if (name == "toString" || name == "paraTexto") {
    ModuleUtils::quantidade(args, 0, 0, "database.int64.toString");
    return Value::fromString(representar());
  }
  if (name == "toNumber" || name == "paraNumero") {
    ModuleUtils::quantidade(args, 0, 0, "database.int64.toNumber");
    if (value < -safe || value > safe)
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "SqlPrecisionError: int64 fora do intervalo NUMBER seguro.",
          "database.int64.toNumber");
    return Value::fromNumber(static_cast<double>(value));
  }
  if (name == "equals" || name == "igual" || name == "compare" ||
      name == "comparar") {
    ModuleUtils::quantidade(args, 1, 1, "database.int64.compare");
    const auto right = parse(args[0]);
    return name == "equals" || name == "igual"
               ? Value::fromBoolean(value == right)
               : Value::fromNumber(value < right   ? -1
                                   : value > right ? 1
                                                   : 0);
  }
  return NativeObject::executarMetodo(name, args);
}
