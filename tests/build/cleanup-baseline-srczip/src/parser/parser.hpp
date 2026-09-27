#pragma once

#include <initializer_list>
#include <string>
#include <vector>

#include "../lexer/token.hpp"
#include "ast.hpp"

class Parser
{
public:
    explicit Parser(const std::vector<Token> &tokens);

    std::vector<ASTNode *> analisar();

private:
    //=====================================
    // Estado
    //=====================================

    std::vector<Token> tokens;
    size_t indice = 0;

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
    ASTNode *apelidos();
    ASTNode *objetoNomeado();
    ASTNode *info();
    ASTNode *biblioteca(bool api);
    FunctionNode *funcaoDeBiblioteca();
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
};
