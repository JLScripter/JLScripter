#pragma once
#include "runtime/core/native_object.hpp"
#include "network/http/server/response.hpp"
#include "std/common/module_utils.hpp"

class ResponseObject final : public NativeObject
{
public:
    explicit ResponseObject(Response &response) : NativeObject("response"), response(response) {}
    Response &obter() const { return response; }
    bool possuiMetodo(const std::string &name) const override { return name == "sendBytes" || name == "enviarBytes"; }
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override
    {
        if (!possuiMetodo(name))
            return NativeObject::executarMetodo(name, args);
        NativeValidation::count(args.size(), 1, 1, "response.sendBytes");
        NativeValidation::parameter(args[0], ParameterSpec("data", {ValueType::BYTES}), "response.sendBytes");
        response.cabecalho("Content-Type", "application/octet-stream");
        response.enviar(ModuleUtils::dadosBrutos(args[0], "response.sendBytes"));
        return Value::semRetorno();
    }

private:
    Response &response;
};
