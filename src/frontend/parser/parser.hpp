#pragma once

#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "frontend/lexer/token.hpp"
#include "frontend/ast/ast.hpp"

class Parser
{
public:
    explicit Parser(const std::vector<Token> &tokens);

    std::vector<ASTNode *> analisar();
    std::vector<std::unique_ptr<ASTNode>> liberarNos();

private:
    //=====================================
    // Estado
    //=====================================

    std::vector<Token> tokens;
    size_t indice = 0;
    size_t profundidade = 0;
    std::vector<std::unique_ptr<ASTNode>> nos;

    template <typename T, typename... Args>
    T *criarNo(Args&&... args)
    {
        auto node = std::make_unique<T>(std::forward<Args>(args)...);
        T *pointer = node.get();
        nos.push_back(std::move(node));
        return pointer;
    }

    //=====================================
    // Navegação
    //=====================================

    Token &atual();
    Token &anterior();

    bool terminou();

    Token avancar();

    bool verificar(TokenType tipo);

    bool proximo(TokenType tipo);

    bool aceitar(TokenType tipo);

    bool match(std::initializer_list<TokenType> tipos);

    bool palavraAnterior(const std::string& palavra);

    bool estruturaPortugues(TokenType tipo);

    Token consumir(
        TokenType tipo,
        const std::string &mensagem = "");

    void sincronizar();

    void validarIdioma(
    bool portugues,
    const Token& token,
    const std::string& ingles,
    const std::string& portuguesLexema);

    //=====================================
    // Declarações
    //=====================================

    ASTNode *declaracao();

    ASTNode *variavel();

    ASTNode *funcao();

    ASTNode *importar();
    ASTNode *objetoNomeado();
    ASTNode *funcaoAnonima();
    void parametrosDaFuncao(
        std::vector<std::string> &parametros,
        std::vector<ASTNode *> &valoresPadrao);

    ASTNode *retorno();

    ASTNode *expressionStatement();

    //=====================================
    // Statements
    //=====================================

    ASTNode *statement();

    ASTNode *bloco();

    ASTNode *condicional();

    ASTNode *enquanto();

    ASTNode *para();

    ASTNode *switchStatement();
    ASTNode *tryStatement();

    ASTNode *retornar();

    ASTNode *breakStatement();

    ASTNode *continueStatement();

    //=====================================
    // Expressões
    //=====================================

    ASTNode *expressao();

    ASTNode *atribuicao();

    ASTNode *logicoOu();

    ASTNode *logicoE();

    ASTNode *igualdade();

    ASTNode *comparacao();

    ASTNode *termo();

    ASTNode *fator();

    ASTNode *duracao();

    ASTNode *unario();

    ASTNode *chamada();

    void argumentosDaChamada(
        std::vector<ASTNode *> &posicionais,
        std::vector<NamedArgumentNode *> &nomeados);

    ASTNode *primario();
    UIElementNode *uiRoot();
    UIElementNode *uiElement();
    ObjectNode *styleObject();
};
