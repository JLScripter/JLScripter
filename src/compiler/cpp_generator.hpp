#pragma once

#include <string>
#include <vector>
#include <unordered_map>

#include "frontend/ast/ast.hpp"

class CppGenerator
{
public:
    std::string gerar(const std::vector<ASTNode *> &arvore);

private:
    int nivel = 1;
    std::unordered_map<std::string, FunctionNode *> funcoes;
    std::string expressao(ASTNode *node);
    std::string comando(ASTNode *node, bool adicionarPontoVirgula = true);
    std::string bloco(BlockNode *node);
    std::string indentacao() const;
    std::string escapar(const std::string &texto) const;
    std::string argumentos(const std::vector<ASTNode *> &argumentos);
    std::string argumentos(const CallNode *chamada);
};
