#pragma once
#include "runtime/core/native_object.hpp"
#include "network/http/server/request.hpp"
#include "runtime/core/value.hpp"
#include "runtime/core/function_spec.hpp"

class RequestObject final : public NativeObject
{
public:
    explicit RequestObject(Request request) : NativeObject("request"), request(std::move(request)) {}
    const Request &obter() const { return request; }
    bool possuiMetodo(const std::string &name) const override { return name == "bytes" || name == "dadosBinarios"; }
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override
    {
        if (!possuiMetodo(name))
            return NativeObject::executarMetodo(name, args);
        NativeValidation::count(args.size(), 0, 0, "request.bytes");
        return Value::fromBytes(std::vector<std::uint8_t>(request.corpo.begin(), request.corpo.end()));
    }

private:
    Request request;
};
