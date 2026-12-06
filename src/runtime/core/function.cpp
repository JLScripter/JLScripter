#include "runtime/core/function.hpp"

Function::Function(
    const std::string &nome,
    const std::vector<std::string> &parametros,
    ASTNode *corpo,
    Scope *closure,
    const std::vector<ASTNode *> &valoresPadrao)
{
    this->nome = nome;
    this->parametros = parametros;
    this->valoresPadrao = valoresPadrao;
    this->corpo = corpo;
    this->closure = closure;
}

Function::Function(
    const std::string &nome,
    const std::vector<std::string> &parametros,
    ASTNode *corpo,
    std::shared_ptr<Scope> closure,
    const std::vector<ASTNode *> &valoresPadrao)
    : nome(nome), parametros(parametros), valoresPadrao(valoresPadrao), corpo(corpo),
      closure(closure.get()), closureRetida(std::move(closure))
{
}

const std::string &Function::getNome() const
{
    return nome;
}

const std::vector<std::string> &Function::getParametros() const
{
    return parametros;
}

ASTNode *Function::getCorpo() const
{
    return corpo;
}

Scope *Function::getClosure() const
{
    return closure;
}

const std::vector<ASTNode *> &Function::getValoresPadrao() const
{
    return valoresPadrao;
}

std::shared_ptr<Function> Function::capturarClosure(Scope *raizEstavel) const
{
    std::shared_ptr<Function> result;
    if(closureRetida)result=std::make_shared<Function>(nome,parametros,corpo,closureRetida,valoresPadrao);
    else if(!closure||closure==raizEstavel)result=std::make_shared<Function>(nome,parametros,corpo,raizEstavel,valoresPadrao);
    else result=std::make_shared<Function>(nome,parametros,corpo,Scope::capturar(closure,raizEstavel),valoresPadrao);
    result->setAsync(asynchronous);return result;
}
