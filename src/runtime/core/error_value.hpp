#pragma once
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

struct ErrorInfo
{
    std::string type = "Error", message, url, method;
    int status = 0;
    bool timeout = false, cancelled = false;
    JLErrorCode code = JLErrorCode::ARGUMENT;
};

class ErrorValue final : public NativeObject
{
public:
    explicit ErrorValue(ErrorInfo info);
    const ErrorInfo info;
    std::string representar() const override;
    std::string paraJson() const override;
    bool possuiPropriedade(const std::string &name) const override;
    Value obterPropriedade(const std::string &name) const override;
};

class ValueError final : public JLRuntimeError
{
public:
    const Value detail;
    explicit ValueError(Value error);
};

Value errorValue(ErrorInfo info);
Value errorValue(const std::string &type, const std::string &message);
