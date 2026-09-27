#pragma once

#include "value.hpp"

#include <string>
#include <memory>
#include <unordered_map>

// Declaração antecipada
class FunctionNode;

class Scope
{
private:

    std::unordered_map<
        std::string,
        std::shared_ptr<Value>
    > variaveis;

    // Funções da JLScript
    std::unordered_map<
        std::string,
        FunctionNode*
    > funcoes;

    Scope* pai;
    std::shared_ptr<Scope> paiRetido;

public:

    Scope(
        Scope* pai = nullptr
    );

    // ==========================
    // Variáveis
    // ==========================

    void definir(
        const std::string& nome,
        const Value& valor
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

    // ==========================
    // Funções
    // ==========================

    void definirFuncao(
        const std::string& nome,
        FunctionNode* funcao
    );

    FunctionNode* obterFuncao(
        const std::string& nome
    );

    bool existeFuncao(
        const std::string& nome
    );

    static std::shared_ptr<Scope> capturar(Scope* escopo, Scope* raizEstavel);
};
