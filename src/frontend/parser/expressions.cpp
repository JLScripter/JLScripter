#include "frontend/parser/parser.hpp"
#include "runtime/time/duration.hpp"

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

        return criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        node = criarNo<BinaryNode>(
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

        return criarNo<UnaryNode>(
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
        return criarNo<DurationNode>(node, unidade);
    }
    if (verificar(TokenType::IDENTIFICADOR))
    {
        const std::string unit = atual().lexema;
        // Unidades visuais são sufixos sem espaço (`20px`). Um identificador
        // separado, como em `valor * 2 passo++`, inicia a próxima expressão e
        // não pode ser consumido como uma unidade inventada.
        const bool attached = anterior().linha == atual().linha &&
                              atual().coluna == anterior().coluna + static_cast<int>(unit.size());
        if (attached && (unit == "px" || unit == "vh" || unit == "vw" || unit == "rem" || unit == "em"))
        {
            avancar();
            return criarNo<StyleLengthNode>(node, unit);
        }
        if (attached && node->tipo == NodeType::NUMBER)
            throw std::runtime_error("StyleUnitError: unidade de estilo desconhecida '" + unit + "'. Use px, %, vh, vw, rem ou em.");
    }
    if (verificar(TokenType::MODULO))
    {
        const bool attached = anterior().linha == atual().linha &&
                              atual().coluna == anterior().coluna + 1;
        if (attached)
        {
            avancar();
            return criarNo<StyleLengthNode>(node, "%");
        }
    }

    return node;
}
