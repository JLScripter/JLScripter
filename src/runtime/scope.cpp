#include "scope.hpp"
#include "../parser/ast.hpp"
#include <stdexcept>

Scope::Scope(
    Scope* pai
)
{
    this->pai = pai;
}

void Scope::definir(
    const std::string& nome,
    const Value& valor
)
{
    variaveis[nome] = std::make_shared<Value>(valor);
}

bool Scope::existe(
    const std::string& nome
)
{

    if(variaveis.count(nome))
        return true;

    if(pai)
        return pai->existe(nome);

    return false;
}

Value Scope::obter(
    const std::string& nome
)
{

    auto it =
        variaveis.find(nome);

    if(it != variaveis.end())
    {
        return *it->second;
    }

    if(pai)
    {
        return pai->obter(nome);
    }

    throw std::runtime_error(
        "Variavel nao encontrada: " +
        nome
    );

}
void Scope::atribuir(
    const std::string& nome,
    const Value& valor
)
{

    auto it =
        variaveis.find(nome);

    if(it != variaveis.end())
    {
        *it->second = valor;
        return;
    }

    if(pai)
    {
        pai->atribuir(
            nome,
            valor
        );
        return;
    }

    throw std::runtime_error(
        "Variavel nao encontrada: " +
        nome
    );

}
void Scope::definirFuncao(
    const std::string& nome,
    FunctionNode* funcao
)
{
    funcoes[nome] = funcao;
}
bool Scope::existeFuncao(
    const std::string& nome
)
{
    if(funcoes.count(nome))
        return true;

    if(pai)
        return pai->existeFuncao(nome);

    return false;
}
FunctionNode* Scope::obterFuncao(
    const std::string& nome
)
{
    auto it = funcoes.find(nome);

    if(it != funcoes.end())
        return it->second;

    if(pai)
        return pai->obterFuncao(nome);

    throw std::runtime_error(
        "Funcao nao encontrada: " + nome
    );
}

std::shared_ptr<Scope> Scope::capturar(Scope* escopo, Scope* raizEstavel)
{
    if (!escopo || escopo == raizEstavel) return {};
    auto copia = std::make_shared<Scope>();
    // O mapa é copiado, mas cada binding é compartilhado. Assim closures
    // preservam o ambiente léxico completo e observam atribuições posteriores
    // sem depender da vida do Scope original na pilha.
    copia->variaveis = escopo->variaveis;
    copia->funcoes = escopo->funcoes;
    if (escopo->pai == raizEstavel)
    {
        copia->pai = raizEstavel;
    }
    else if (escopo->pai)
    {
        copia->paiRetido = capturar(escopo->pai, raizEstavel);
        copia->pai = copia->paiRetido.get();
    }
    return copia;
}
