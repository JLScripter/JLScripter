#pragma once

#include "std/cli/cli_module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <map>
#include <string>
#include <vector>

class CliApp final : public NativeObject
{
public:
    CliApp(std::string nome, CliModule::CallbackFactory callbackFactory);
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    struct Opcao
    {
        std::string nome;
        std::string tipo = "str";
        std::string descricao;
        Value padrao = Value::null();
        bool flag = false;
    };

    std::string nomeApp;
    std::string versaoApp;
    CliModule::CallbackFactory callbackFactory;
    std::map<std::string, CliModule::Callback> comandos;
    std::vector<std::string> ordemComandos;
    std::map<std::string, Opcao> opcoes;
    std::vector<std::string> ordemOpcoes;

    Value executar();
    void ajuda() const;
};
