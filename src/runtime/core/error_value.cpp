#include "runtime/core/error_value.hpp"
#include <utility>

ErrorValue::ErrorValue(ErrorInfo value) : NativeObject("Error"), info(std::move(value)) {}
std::string ErrorValue::representar() const { return info.type + ": " + info.message; }
std::string ErrorValue::paraJson() const
{ throw JLRuntimeError(JLErrorCode::TYPE, "Erro nativo exige selecao explicita dos campos para JSON.", "error"); }
bool ErrorValue::possuiPropriedade(const std::string &name) const
{
    return name == "tipo" || name == "type" || name == "mensagem" || name == "message" ||
           name == "url" || name == "metodo" || name == "method" || name == "status" ||
           name == "timeout" || name == "cancelado" || name == "cancelled" ||
           name == "code" || name == "codigo" || name == "category" || name == "categoria";
}
Value ErrorValue::obterPropriedade(const std::string &name) const
{
    if (name == "tipo" || name == "type") return Value::fromString(info.type);
    if (name == "mensagem" || name == "message") return Value::fromString(info.message);
    if (name == "url") return Value::fromString(info.url);
    if (name == "metodo" || name == "method") return Value::fromString(info.method);
    if (name == "status") return Value::fromNumber(info.status);
    if (name == "timeout") return Value::fromBoolean(info.timeout);
    if (name == "cancelado" || name == "cancelled") return Value::fromBoolean(info.cancelled);
    if (name == "code" || name == "codigo") return Value::fromString(JLError::identificador(info.code));
    if (name == "category" || name == "categoria") return Value::fromString(info.type);
    throw JLRuntimeError(JLErrorCode::ARGUMENT, "Propriedade inexistente em Error.", "error");
}
Value errorValue(ErrorInfo info) { return Value::fromNative(std::make_shared<ErrorValue>(std::move(info))); }
Value errorValue(const std::string &type, const std::string &message)
{
    ErrorInfo info; info.type = type; info.message = message;
    if (type.rfind("Api",0) == 0) info.code = JLErrorCode::HTTP;
    return errorValue(std::move(info));
}
namespace
{
    const ErrorValue *error(const Value &value)
    { return value.tipo == ValueType::NATIVE_OBJECT ? dynamic_cast<ErrorValue *>(value.nativo.get()) : nullptr; }
}
ValueError::ValueError(Value value)
    : JLRuntimeError(error(value) ? error(value)->info.code : JLErrorCode::ARGUMENT,
                     error(value) ? error(value)->representar() : value.toString()), detail(std::move(value))
{ category = error(detail) ? error(detail)->info.type : "user"; }
