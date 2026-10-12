#include "frontend/parser/parser.hpp"
#include "diagnostics/runtime_error.hpp"

#include <initializer_list>
#include <stdexcept>

//=====================================
// CONSTRUTOR
//=====================================

Parser::Parser(
    const std::vector<Token>& tokens
)
    : tokens(tokens), indice(0)
{
    if (tokens.empty())
        throw std::runtime_error("JL002: fluxo de tokens vazio.");
    if (tokens.size() > 1000001)
        throw std::runtime_error("JL002: fluxo excede o limite seguro de tokens.");
}

std::vector<std::unique_ptr<ASTNode>> Parser::liberarNos()
{
    return std::move(nos);
}

//=====================================
// ANALISAR
//=====================================

std::vector<ASTNode*> Parser::analisar()
{
    std::vector<ASTNode*> arvore;

    while (!terminou())
    {
        arvore.push_back(
            declaracao()
        );
    }

    return arvore;
}

//=====================================
// TOKEN ATUAL
//=====================================

Token& Parser::atual()
{
    if (indice >= tokens.size())
    {
        return tokens.back();
    }

    return tokens[indice];
}

//=====================================
// TOKEN ANTERIOR
//=====================================

Token& Parser::anterior()
{
    if (indice == 0)
    {
        return tokens.front();
    }

    return tokens[indice - 1];
}

//=====================================
// FIM DOS TOKENS
//=====================================

bool Parser::terminou()
{
    return indice >= tokens.size() ||
           atual().tipo == TokenType::FIM;
}

//=====================================
// AVANÇAR
//=====================================

Token Parser::avancar()
{
    if (!terminou())
    {
        indice++;
    }

    return anterior();
}

//=====================================
// VERIFICAR
//=====================================

bool Parser::verificar(
    TokenType tipo
)
{
    if (terminou())
    {
        return false;
    }

    return atual().tipo == tipo;
}

//=====================================
// PRÓXIMO TOKEN
//=====================================

bool Parser::proximo(
    TokenType tipo
)
{
    if (indice + 1 >= tokens.size())
    {
        return false;
    }

    return tokens[indice + 1].tipo == tipo;
}

//=====================================
// ACEITAR
//=====================================

bool Parser::aceitar(
    TokenType tipo
)
{
    if (verificar(tipo))
    {
        avancar();
        return true;
    }

    return false;
}

//=====================================
// MATCH
//=====================================

bool Parser::match(
    std::initializer_list<TokenType> tipos
)
{
    for (TokenType tipo : tipos)
    {
        if (verificar(tipo))
        {
            avancar();
            return true;
        }
    }

    return false;
}

//=====================================
// CONSUMIR
//=====================================

Token Parser::consumir(
    TokenType tipo,
    const std::string& mensagem
)
{
    if (verificar(tipo))
    {
        return avancar();
    }

          throw std::runtime_error(
        "Linha " + std::to_string(atual().linha) +
        " Coluna " + std::to_string(atual().coluna) +
        ": " + mensagem +
        "\nEncontrado: \"" +
        atual().lexema +
        "\""
    );
}

bool Parser::estruturaPortugues(TokenType tipo)
{
    Token token = consumir(tipo);

    switch (tipo)
    {
        case TokenType::IF:
            return token.lexema == "se";

        case TokenType::WHILE:
            return token.lexema == "enquanto";

        case TokenType::FOR:
            return token.lexema == "para";

        case TokenType::SWITCH:
            return token.lexema == "escolha";

        default:
            return false;
    }
}


void Parser::validarIdioma(
    bool portugues,
    const Token& token,
    const std::string& ingles,
    const std::string& portuguesLexema)
{
    if (portugues && token.lexema != portuguesLexema)
    {
        throw JLRuntimeError(JLErrorCode::SYNTAX,
            "Mistura de idiomas na estrutura.");
    }

    if (!portugues && token.lexema != ingles)
    {
        throw JLRuntimeError(JLErrorCode::SYNTAX,
            "Mistura de idiomas na estrutura.");
    }
}

bool Parser::palavraAnterior(const std::string& palavra)
{
    return anterior().lexema == palavra;
}
//=====================================
// SINCRONIZAR
//=====================================

void Parser::sincronizar()
{
    avancar();

    while (!terminou())
    {
        if (anterior().tipo == TokenType::PONTO_VIRGULA)
        {
            return;
        }

        switch (atual().tipo)
        {
            case TokenType::LET:
            case TokenType::FUNC:
            case TokenType::IF:
            case TokenType::FOR:
            case TokenType::WHILE:
            case TokenType::RETORNE:
            case TokenType::IMPORT:
                return;

            default:
                break;
        }

        avancar();

        
    }
}
