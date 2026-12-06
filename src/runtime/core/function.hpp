#pragma once

#include "frontend/ast/ast.hpp"
#include "runtime/core/scope.hpp"

#include <string>
#include <vector>
#include <memory>

class Function
{
private:

    std::string nome;
    bool asynchronous = false;

    std::vector<std::string> parametros;
    std::vector<ASTNode *> valoresPadrao;

    ASTNode* corpo;

    Scope* closure;
    std::shared_ptr<Scope> closureRetida;

public:

    Function(
        const std::string& nome,
        const std::vector<std::string>& parametros,
        ASTNode* corpo,
        Scope* closure,
        const std::vector<ASTNode *>& valoresPadrao = {}
    );

    Function(
        const std::string& nome,
        const std::vector<std::string>& parametros,
        ASTNode* corpo,
        std::shared_ptr<Scope> closure,
        const std::vector<ASTNode *>& valoresPadrao = {}
    );

    bool isAsync() const {return asynchronous;}
    void setAsync(bool value) {asynchronous=value;}
    const std::string& getNome() const;

    const std::vector<std::string>& getParametros() const;
    const std::vector<ASTNode *>& getValoresPadrao() const;

    ASTNode* getCorpo() const;

    Scope* getClosure() const;
    std::shared_ptr<Function> capturarClosure(Scope* raizEstavel) const;
};
