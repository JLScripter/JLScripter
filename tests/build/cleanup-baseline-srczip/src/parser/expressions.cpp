#include "parser.hpp"
#include "../std/time/duration.hpp"

#include <stdexcept>

//=====================================
// EXPRESSÃO
//=====================================

ASTNode* Parser::expressao()
{
    return atribuicao();
}

//=====================================
// ATRIBUIÇÃO
//=====================================

ASTNode* Parser::atribuicao()
{

    ASTNode* esquerda = logicoOu();

    if (aceitar(TokenType::ATRIBUICAO))
    {

        Token op = anterior();

        ASTNode* direita = atribuicao();

        return new BinaryNode(
            op.lexema,
            esquerda,
            direita
        );

    }

    return esquerda;

}

//=====================================
// ||
//=====================================

ASTNode* Parser::logicoOu()
{

    ASTNode* node = logicoE();

    while (aceitar(TokenType::OU_LOGICO))
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            logicoE()
        );

    }

    return node;

}

//=====================================
// &&
//=====================================

ASTNode* Parser::logicoE()
{

    ASTNode* node = igualdade();

    while (aceitar(TokenType::E_LOGICO))
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            igualdade()
        );

    }

    return node;

}

//=====================================
// == !=
//=====================================

ASTNode* Parser::igualdade()
{

    ASTNode* node = comparacao();

    while (
        aceitar(TokenType::IGUAL) ||
        aceitar(TokenType::DIFERENTE)
    )
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            comparacao()
        );

    }

    return node;

}

//=====================================
// > < >= <=
//=====================================

ASTNode* Parser::comparacao()
{

    ASTNode* node = termo();

    while (

        aceitar(TokenType::MAIOR) ||

        aceitar(TokenType::MENOR) ||

        aceitar(TokenType::MAIOR_IGUAL) ||

        aceitar(TokenType::MENOR_IGUAL)

    )
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            termo()
        );

    }

    return node;

}

//=====================================
// + -
//=====================================

ASTNode* Parser::termo()
{

    ASTNode* node = fator();

    while (

        aceitar(TokenType::MAIS) ||

        aceitar(TokenType::MENOS)

    )
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            fator()
        );

    }

    return node;

}

//=====================================
// * / %
//=====================================

ASTNode* Parser::fator()
{

    ASTNode* node = duracao();

    while (

        aceitar(TokenType::MULTIPLICACAO) ||

        aceitar(TokenType::DIVISAO) ||

        aceitar(TokenType::MODULO)

    )
    {

        Token op = anterior();

        node = new BinaryNode(
            op.lexema,
            node,
            duracao()
        );

    }

    return node;

}

//=====================================
// ! -
//=====================================

ASTNode* Parser::unario()
{

    if (

        aceitar(TokenType::NEGACAO) ||

        aceitar(TokenType::MENOS)

    )
    {

        Token op = anterior();

        return new UnaryNode(
            op.lexema,
            unario()
        );

    }

    return chamada();

}

ASTNode* Parser::duracao()
{
    ASTNode* node = unario();
    if (verificar(TokenType::IDENTIFICADOR) && Duration::unidadeValida(atual().lexema))
    {
        const std::string unidade = avancar().lexema;
        return new DurationNode(node, unidade);
    }

    return node;
}
