#include "frontend/parser/parser.hpp"

#include <stdexcept>

//==================================================
// EXPRESSÕES PRIMÁRIAS
//==================================================

ASTNode *Parser::primario()
{
    struct GuardaProfundidade
    {
        size_t& valor;
        explicit GuardaProfundidade(size_t& v) : valor(v)
        {
            if (++valor > 512)
            {
                --valor;
                throw std::runtime_error("JL002: expressoes excedem o limite seguro de 512 niveis.");
            }
        }
        ~GuardaProfundidade() { --valor; }
    } guarda(profundidade);

    if (aceitar(TokenType::FUNC))
    {
        return funcaoAnonima();
    }

    // Número
    if (aceitar(TokenType::NUMERO))
    {
        return criarNo<NumberNode>(
            std::stod(anterior().lexema));
    }

    // String
    if (aceitar(TokenType::STRING))
    {
        return criarNo<StringNode>(
            anterior().lexema);
    }

    // true
    if (aceitar(TokenType::TRUE))
    {
        return criarNo<BooleanNode>(true);
    }

    // false
    if (aceitar(TokenType::FALSE))
    {
        return criarNo<BooleanNode>(false);
    }

    // null
    if (aceitar(TokenType::NULL_VALUE))
    {
        return criarNo<NullNode>();
    }

    // Referência explícita a um módulo oficial já importado: #connector.adb(...)
    // O '#' qualifica o namespace; o identificador continua apontando para a
    // mesma instância registrada pelo sistema de imports.
    if (aceitar(TokenType::HASH))
    {
        Token modulo = consumir(TokenType::IDENTIFICADOR,
                                "Esperado nome do módulo oficial após '#'.");
        return criarNo<IdentifierNode>(modulo.lexema);
    }

    if (aceitar(TokenType::CHAVE_ABRE))
    {
        std::vector<std::pair<std::string, ASTNode*>> propriedades;
        if (!verificar(TokenType::CHAVE_FECHA))
        {
            do
            {
                Token chave = atual();
                // Palavras-chave também são nomes válidos de propriedades
                // (`{ padrao: 3000, tipo: int }`). O ':' elimina qualquer
                // ambiguidade com statements da linguagem.
                if (verificar(TokenType::IDENTIFICADOR) || proximo(TokenType::DOIS_PONTOS))
                    avancar();
                else
                    throw std::runtime_error("Esperado nome da propriedade no objeto.");
                consumir(TokenType::DOIS_PONTOS,
                    "Esperado ':' apos o nome da propriedade.");
                propriedades.push_back({chave.lexema, expressao()});
                if (!aceitar(TokenType::VIRGULA)) break;
            } while (!verificar(TokenType::CHAVE_FECHA));
        }
        consumir(TokenType::CHAVE_FECHA, "Esperado '}' apos objeto.");
        return criarNo<ObjectNode>(propriedades);
    }

    // Identificador
    // Identificador ou função nativa
    if (
        aceitar(TokenType::IDENTIFICADOR) ||
        aceitar(TokenType::MOSTRAR) ||
        aceitar(TokenType::CHAT) ||
        aceitar(TokenType::INT) ||
        aceitar(TokenType::FLOAT) ||
        aceitar(TokenType::STR) ||
        aceitar(TokenType::BOOL))
    {
        return criarNo<IdentifierNode>(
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

        return criarNo<ListNode>(elementos);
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
