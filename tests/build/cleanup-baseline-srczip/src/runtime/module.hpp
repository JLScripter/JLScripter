#pragma once

#include "value.hpp"
#include "call_arguments.hpp"

#include <string>
#include <functional>
#include <unordered_map>
#include <vector>
#include <unordered_set>

class Module
{
private:

    using NativeMethod = std::function<Value(const std::vector<Value>&)>;
    using NamedNativeMethod = std::function<Value(const CallArguments&)>;

    struct NamedNativeEntry
    {
        std::vector<std::string> parameters;
        NamedNativeMethod method;
    };

    std::string nome;

    std::unordered_map<
        std::string,
        Value
    > membros;

    std::unordered_map<std::string, NativeMethod> metodosNativos;
    std::unordered_map<std::string, NamedNativeEntry> metodosNativosNomeados;
    std::unordered_set<std::string> membrosPrivados;

public:

    Module(
        const std::string& nome
    );

    const std::string& getNome() const;

    void definir(
        const std::string& nome,
        const Value& valor,
        bool privado = false
    );

    void atribuir(
        const std::string& nome,
        const Value& valor
    );

    Value obter(
        const std::string& nome
    );

    bool existe(
        const std::string& nome
    );

    void definirNativo(const std::string& nome, NativeMethod metodo);
    void definirNativoNomeado(const std::string& nome,
                              const std::vector<std::string>& parametros,
                              NamedNativeMethod metodo);
    bool existeNativo(const std::string& nome) const;
    Value executarNativo(const std::string& nome, const std::vector<Value>& argumentos) const;
    Value executarNativo(const std::string& nome, const CallArguments& argumentos) const;
};
