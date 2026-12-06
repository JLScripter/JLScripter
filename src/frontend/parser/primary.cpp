#include "frontend/parser/parser.hpp"

#include <stdexcept>
#include <charconv>
#include <cmath>
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/color_value.hpp"

//==================================================
// EXPRESSÕES PRIMÁRIAS
//==================================================

ASTNode *Parser::primario()
{
    RecursionGuard guarda(profundidade);

    if(contextual(TokenType::ASYNC) && proximo(TokenType::FUNC))
    {
        avancar();avancar();auto *node=static_cast<FunctionExpressionNode *>(funcaoAnonima());node->asynchronous=true;return node;
    }
    if (aceitar(TokenType::FUNC))
    {
        return funcaoAnonima();
    }

    // Número
    if (aceitar(TokenType::NUMERO))
    {
        const auto &literal = anterior();
        double number = 0;
        const auto parsed = std::from_chars(literal.lexema.data(),
            literal.lexema.data() + literal.lexema.size(), number, std::chars_format::general);
        if (parsed.ec != std::errc{} || parsed.ptr != literal.lexema.data() + literal.lexema.size() || !std::isfinite(number))
            throw JLRuntimeError(JLErrorCode::SYNTAX,
                "Linha " + std::to_string(literal.linha) + " Coluna " + std::to_string(literal.coluna) +
                ": literal numerico fora do intervalo representavel.", "parser.number");
        return criarNo<NumberNode>(number);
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
        std::string literal = "#";
        size_t cursor = indice;
        size_t end = anterior().fim;
        while (cursor < tokens.size() &&
               (tokens[cursor].tipo == TokenType::IDENTIFICADOR || tokens[cursor].tipo == TokenType::NUMERO) &&
               tokens[cursor].inicio == end)
        {
            literal += tokens[cursor].lexema;
            end = tokens[cursor].fim;
            ++cursor;
        }
        ColorValue color;
        if (ColorValue::parseHex(literal, color) || contextoValorCor)
        {
            while (indice < cursor) avancar();
            if (ColorValue::parseHex(literal, color)) return criarNo<ColorNode>(std::move(literal));
            return criarNo<StringNode>(std::move(literal));
        }
        Token modulo = consumir(TokenType::IDENTIFICADOR,
                                "Esperado nome do módulo oficial após '#'.");
        return criarNo<IdentifierNode>(modulo.lexema);
    }

    if (aceitar(TokenType::CHAVE_ABRE))
    {
        struct RestoreCondition { bool &state; bool old; ~RestoreCondition() { state = old; } } restore{contextoCondicional, contextoCondicional};
        contextoCondicional = false;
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
        struct RestoreCondition { bool &state; bool old; ~RestoreCondition() { state = old; } } restore{contextoCondicional, contextoCondicional};
        contextoCondicional = false;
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
    // Arrow functions share the ordinary closure and call machinery. Look
    // ahead without consuming tokens so grouped expressions stay unchanged.
    if (verificar(TokenType::PARENTESE_ABRE))
    {
        size_t cursor = indice + 1;
        bool parameters = true;
        if (cursor < tokens.size() && tokens[cursor].tipo != TokenType::PARENTESE_FECHA)
        {
            while (cursor < tokens.size())
            {
                if (tokens[cursor++].tipo != TokenType::IDENTIFICADOR) { parameters = false; break; }
                if (cursor < tokens.size() && tokens[cursor].tipo == TokenType::VIRGULA) { ++cursor; continue; }
                break;
            }
        }
        if (parameters && cursor + 1 < tokens.size() && tokens[cursor].tipo == TokenType::PARENTESE_FECHA &&
            tokens[cursor + 1].tipo == TokenType::ARROW)
        {
            avancar();
            std::vector<std::string> names;
            std::vector<ASTNode *> defaults;
            parametrosDaFuncao(names, defaults);
            consumir(TokenType::PARENTESE_FECHA);
            consumir(TokenType::ARROW);
            ControlContext context(*this, ControlContext::Function);
            ASTNode *value = expressao();
            auto *body = criarNo<BlockNode>(std::vector<ASTNode *>{criarNo<ReturnNode>(value)});
            return criarNo<FunctionExpressionNode>(names, body, defaults);
        }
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
