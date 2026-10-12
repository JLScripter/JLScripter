#include "runtime/core/object.hpp"

#include <algorithm>
#include <stdexcept>

Object::Object()
{
}

void Object::definir(
    const std::string& nome,
    const Value& valor
)
{
    if (propriedades.find(nome) == propriedades.end())
        ordemPropriedades.push_back(nome);
    propriedades[nome] = valor;
}

void Object::atribuir(
    const std::string& nome,
    const Value& valor
)
{
    auto it = propriedades.find(nome);

    if (it == propriedades.end())
    {
        throw std::runtime_error(
            "Propriedade nao encontrada: " + nome
        );
    }

    it->second = valor;
}

Value Object::obter(
    const std::string& nome
)
{
    auto it = propriedades.find(nome);

    if (it == propriedades.end())
    {
        throw std::runtime_error(
            "Propriedade nao encontrada: " + nome
        );
    }

    return it->second;
}

bool Object::existe(
    const std::string& nome
)
{
    return propriedades.find(nome)
        != propriedades.end();
}

void Object::remover(
    const std::string& nome
)
{
    propriedades.erase(nome);
    ordemPropriedades.erase(
        std::remove(ordemPropriedades.begin(), ordemPropriedades.end(), nome),
        ordemPropriedades.end());
}

void Object::limpar()
{
    propriedades.clear();
    ordemPropriedades.clear();
    representacaoTexto.clear();
    possuiRepresentacaoTexto = false;
}

int Object::tamanho() const
{
    return static_cast<int>(
        propriedades.size()
    );
}

const std::unordered_map<std::string, Value>& Object::itens() const
{
    return propriedades;
}

const std::vector<std::string>& Object::ordem() const
{
    return ordemPropriedades;
}

void Object::definirRepresentacao(const std::string& texto)
{
    representacaoTexto = texto;
    possuiRepresentacaoTexto = true;
}

bool Object::possuiRepresentacao() const
{
    return possuiRepresentacaoTexto;
}

const std::string& Object::representacao() const
{
    return representacaoTexto;
}
