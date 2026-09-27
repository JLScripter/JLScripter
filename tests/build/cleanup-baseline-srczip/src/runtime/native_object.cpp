#include "native_object.hpp"
#include "value.hpp"
#include "call_arguments.hpp"

#include <stdexcept>

NativeObject::NativeObject(std::string tipo)
    : nomeTipo(std::move(tipo))
{
}

const std::string& NativeObject::tipo() const
{
    return nomeTipo;
}

bool NativeObject::possuiMetodo(const std::string&) const
{
    return false;
}

Value NativeObject::executarMetodo(const std::string& nome, const std::vector<Value>&)
{
    throw std::runtime_error("Método nativo não suportado: " + nome + ".");
}

Value NativeObject::executarMetodoNomeado(const std::string& nome, const CallArguments& argumentos)
{
    if (argumentos.hasNamed())
        throw std::runtime_error("ArgumentError: o método nativo '" + nome +
                                 "' não declara argumentos nomeados.");
    return executarMetodo(nome, argumentos.positional);
}
