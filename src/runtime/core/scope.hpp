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

    // File overlays contain only manifest aliases. Ordinary declarations still
    // belong to the importing scope, as required by source imports.
    bool fileOverlay = false;
    Scope &declarationScope();
    Value *findValue(const std::string &name);
    Scope* pai;
    std::shared_ptr<Scope> paiRetido;
    struct CaptureRegistry;
    std::shared_ptr<CaptureRegistry> capturas;

public:

    Scope(
        Scope* pai = nullptr
    );

    Scope(Scope *parent, const std::vector<std::pair<std::string, Value>> &fileAliases);
    bool hasFileOverlay() const;
    bool containsModule(const Module *module);

    // ==========================
    // Variáveis
    // ==========================

    void definir(
        const std::string& nome,
        const Value& valor
    );
    void definirLote(const std::vector<std::pair<std::string, Value>> &bindings);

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
