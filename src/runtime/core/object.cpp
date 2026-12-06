#include "runtime/core/object.hpp"

#include <algorithm>
#include <stdexcept>
#include "diagnostics/runtime_error.hpp"

Object::Object(bool caseInsensitive) : insensitive(caseInsensitive) {}
std::string Object::key(const std::string &name) const
{
    if (!insensitive) return name;
    auto result=name;
    std::transform(result.begin(),result.end(),result.begin(),[](unsigned char c){return c>='A'&&c<='Z'?static_cast<char>(c+32):static_cast<char>(c);});
    return result;
}

void Object::exigirMutavel() const
{
    if (imutavel)
        throw JLRuntimeError(JLErrorCode::TYPE, "FrozenObjectError: objeto congelado nao pode ser alterado.", "object");
}
void Object::congelar() { imutavel = true; }
bool Object::congelado() const { return imutavel; }
void Object::renomear(const std::string &oldInput, const std::string &newInput)
{
    const auto nome=key(oldInput), novoNome=key(newInput);
    exigirMutavel();
    if (!existe(nome))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ObjectKeyError: chave inexistente: " + nome, "object.rename");
    if (nome == novoNome)
        return;
    if (existe(novoNome))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ObjectKeyError: chave de destino ja existe: " + novoNome, "object.rename");
    const Value value = obter(nome);
    propriedades.emplace(novoNome, value);
    propriedades.erase(nome);
    for (auto &name : ordemPropriedades)
        if (name == nome)
        {
            name = novoNome;
            break;
        }
    possuiRepresentacaoTexto = false;
}
void Object::substituir(const Object &outro)
{
    exigirMutavel();
    std::unordered_map<std::string,Value> values;
    std::vector<std::string> order;
    for(const auto &name:outro.ordemPropriedades) { auto normalized=key(name); if(!values.count(normalized))order.push_back(normalized); values[normalized]=outro.propriedades.at(name); }
    propriedades.swap(values);
    ordemPropriedades.swap(order);
    possuiRepresentacaoTexto = false;
}

void Object::definir(
    const std::string &inputName,
    const Value &valor)
{
    const auto nome=key(inputName);
    exigirMutavel();
    if (propriedades.find(nome) == propriedades.end())
        ordemPropriedades.push_back(nome);
    propriedades[nome] = valor;
}

void Object::atribuir(
    const std::string &inputName,
    const Value &valor)
{
    const auto nome=key(inputName);
    exigirMutavel();
    auto it = propriedades.find(nome);

    if (it == propriedades.end())
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ObjectKeyError: propriedade nao encontrada: " + nome, "object.set");
    }

    it->second = valor;
}

Value Object::obter(
    const std::string &inputName) const
{
    const auto nome=key(inputName);
    auto it = propriedades.find(nome);

    if (it == propriedades.end())
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ObjectKeyError: propriedade nao encontrada: " + nome, "object.get");
    }

    return it->second;
}

bool Object::existe(
    const std::string &inputName) const
{
    const auto nome=key(inputName);
    return propriedades.find(nome) != propriedades.end();
}

void Object::remover(
    const std::string &inputName)
{
    const auto nome=key(inputName);
    exigirMutavel();
    propriedades.erase(nome);
    ordemPropriedades.erase(
        std::remove(ordemPropriedades.begin(), ordemPropriedades.end(), nome),
        ordemPropriedades.end());
}

void Object::limpar()
{
    exigirMutavel();
    propriedades.clear();
    ordemPropriedades.clear();
    representacaoTexto.clear();
    possuiRepresentacaoTexto = false;
}

int Object::tamanho() const
{
    return static_cast<int>(
        propriedades.size());
}

const std::unordered_map<std::string, Value> &Object::itens() const
{
    return propriedades;
}

const std::vector<std::string> &Object::ordem() const
{
    return ordemPropriedades;
}

void Object::definirRepresentacao(const std::string &texto)
{
    representacaoTexto = texto;
    possuiRepresentacaoTexto = true;
}

bool Object::possuiRepresentacao() const
{
    return possuiRepresentacaoTexto;
}

const std::string &Object::representacao() const
{
    return representacaoTexto;
}
