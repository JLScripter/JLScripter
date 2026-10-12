#pragma once

#include "runtime/core/value.hpp"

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
    struct CaptureRegistry;
    std::shared_ptr<CaptureRegistry> capturas;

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
    std::vector<std::string> nomesLocais() const;
    // Runtime shutdown only, after all callback producers have stopped.
    // Releases shared bindings in captured scopes to break closure cycles.
    void encerrar();
    std::size_t capturasVivas() const;
};
