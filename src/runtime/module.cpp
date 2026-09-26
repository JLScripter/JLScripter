#include "module.hpp"

#include <stdexcept>
#include <utility>
#include <algorithm>

Module::Module(
    const std::string& nome
)
{
    this->nome = nome;
}

const std::string& Module::getNome() const
{
    return nome;
}

void Module::definir(
    const std::string& nome,
    const Value& valor,
    bool privado
)
{
    membros[nome] = valor;
    if (privado) membrosPrivados.insert(nome);
    else membrosPrivados.erase(nome);
}

void Module::atribuir(
    const std::string& nome,
    const Value& valor
)
{

    auto it = membros.find(nome);

    if(it == membros.end())
    {
        throw std::runtime_error(
            "Membro nao encontrado: " +
            nome
        );
    }

    it->second = valor;
}

Value Module::obter(
    const std::string& nome
)
{
    if (membrosPrivados.count(nome))
        throw std::runtime_error("Membro privado nao pode ser acessado externamente: " + nome);

    auto it = membros.find(nome);

    if(it == membros.end())
    {
        throw std::runtime_error(
            "Membro nao encontrado: " +
            nome
        );
    }

    return it->second;
}

bool Module::existe(
    const std::string& nome
)
{
    return membros.count(nome);
}

void Module::definirNativo(const std::string& nome, NativeMethod metodo)
{
    metodosNativos[nome] = std::move(metodo);
}

void Module::definirNativoNomeado(const std::string& nome,
                                  const std::vector<std::string>& parametros,
                                  NamedNativeMethod metodo)
{
    metodosNativosNomeados[nome] = {parametros, std::move(metodo)};
}

bool Module::existeNativo(const std::string& nome) const
{
    return metodosNativos.count(nome) != 0 || metodosNativosNomeados.count(nome) != 0;
}


Value Module::executarNativo(const std::string& nome, const CallArguments& argumentos) const
{
    const auto nomeado = metodosNativosNomeados.find(nome);
    if (nomeado != metodosNativosNomeados.end())
    {
        for (const auto &item : argumentos.named)
        {
            const auto parametro = std::find(nomeado->second.parameters.begin(),
                                             nomeado->second.parameters.end(), item.first);
            if (parametro == nomeado->second.parameters.end())
                throw std::runtime_error("ArgumentError: o argumento '" + item.first +
                                         "' não existe em '" + nome + "'.");
            const size_t indice = static_cast<size_t>(std::distance(nomeado->second.parameters.begin(), parametro));
            if (indice < argumentos.positional.size())
                throw std::runtime_error("ArgumentError: o argumento '" + item.first +
                                         "' foi informado como posicional e também por nome.");
        }
        return nomeado->second.method(argumentos);
    }
    if (argumentos.hasNamed())
        throw std::runtime_error("ArgumentError: a função nativa '" + nome +
                                 "' não declara argumentos nomeados.");
    return executarNativo(nome, argumentos.positional);
}

Value Module::executarNativo(const std::string& nome, const std::vector<Value>& argumentos) const
{
    const auto encontrado = metodosNativos.find(nome);
    if (encontrado == metodosNativos.end())
        throw std::runtime_error("Metodo nativo nao encontrado: " + nome);
    return encontrado->second(argumentos);
}
