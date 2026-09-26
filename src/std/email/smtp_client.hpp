#pragma once

#include "../../runtime/native_object.hpp"
#include "../../runtime/value.hpp"

#include <string>

class Object;

class SmtpClient final : public NativeObject
{
public:
    explicit SmtpClient(Object *configuracao);
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    std::string host;
    int porta = 587;
    std::string usuario;
    std::string senha;
    std::string remetente;
    bool tls = true;

    Value enviar(Object *mensagem);
};
