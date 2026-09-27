#include "parser.hpp"

#include <stdexcept>

//==================================================
// EXPRESSÕES PRIMÁRIAS
//==================================================

ASTNode *Parser::primario()
{
    if (aceitar(TokenType::FUNC))
    {
        return funcaoAnonima();
    }

    // Número
    if (aceitar(TokenType::NUMERO))
    {
        return new NumberNode(
            std::stod(anterior().lexema));
    }

    // String
    if (aceitar(TokenType::STRING))
    {
        return new StringNode(
            anterior().lexema);
    }

    // true
    if (aceitar(TokenType::TRUE))
    {
        return new BooleanNode(true);
    }

    // false
    if (aceitar(TokenType::FALSE))
    {
        return new BooleanNode(false);
    }

    // null
    if (aceitar(TokenType::NULL_VALUE))
    {
        return new NullNode();
    }

    // Referência explícita a um módulo oficial já importado: #connector.adb(...)
    // O '#' qualifica o namespace; o identificador continua apontando para a
    // mesma instância registrada pelo sistema de imports.
    if (aceitar(TokenType::HASH))
    {
        Token modulo = consumir(TokenType::IDENTIFICADOR,
                                "Esperado nome do módulo oficial após '#'.");
        return new IdentifierNode(modulo.lexema);
    }

    if (aceitar(TokenType::CHAVE_ABRE))
    {
        std::vector<std::pair<std::string, ASTNode*>> propriedades;
        if (!verificar(TokenType::CHAVE_FECHA))
        {
            do
            {
                Token chave = consumir(TokenType::IDENTIFICADOR,
                    "Esperado nome da propriedade no objeto.");
                consumir(TokenType::DOIS_PONTOS,
                    "Esperado ':' apos o nome da propriedade.");
                propriedades.push_back({chave.lexema, expressao()});
                if (!aceitar(TokenType::VIRGULA)) break;
            } while (!verificar(TokenType::CHAVE_FECHA));
        }
        consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos objeto.");
        return new ObjectNode(propriedades);
    }

    // Identificador
    // Identificador ou função nativa
    if (
        aceitar(TokenType::IDENTIFICADOR) ||
        aceitar(TokenType::MOSTRAR) ||
        aceitar(TokenType::CHAT) ||
        aceitar(TokenType::API_TIPO) ||
        aceitar(TokenType::INT) ||
        aceitar(TokenType::FLOAT) ||
        aceitar(TokenType::STR) ||
        aceitar(TokenType::BOOL))
    {
        return new IdentifierNode(
            anterior().lexema);
    }

    // Lista [ ]

    if (aceitar(TokenType::COLCHETE_ABRE))
    {
        std::vector<ASTNode *> elementos;

        if (!verificar(TokenType::COLCHETE_FECHA))
        {
            do
            {
                elementos.push_back(
                    expressao());

            } while (aceitar(TokenType::VIRGULA));
        }

        consumir(
            TokenType::COLCHETE_FECHA,
            "Esperado ']' após lista.");

        return new ListNode(elementos);
    }
    // (expressão)
    if (aceitar(TokenType::PARENTESE_ABRE))
    {

        ASTNode *expr = expressao();

        consumir(
            TokenType::PARENTESE_FECHA,
            "Esperado ')' após a expressão.");

        return expr;
    }

    throw std::runtime_error(
        "Linha " +
        std::to_string(atual().linha) +
        ": Expressao inesperada \"" +
        atual().lexema + "\"");
}
