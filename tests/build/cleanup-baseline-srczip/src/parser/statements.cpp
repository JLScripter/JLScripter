#include "parser.hpp"

#include <stdexcept>

//=====================================
// STATEMENTS
//=====================================

ASTNode *Parser::statement()
{

    if (verificar(TokenType::IF))
        return condicional();

    if (verificar(TokenType::WHILE))
        return enquanto();

    if (verificar(TokenType::FOR))
        return para();

    if (verificar(TokenType::SWITCH))
        return switchStatement();

    if (verificar(TokenType::RETORNE))
        return retornar();

    if (verificar(TokenType::CHAVE_ABRE))
        return bloco();

    if (verificar(TokenType::BREAK))
        return breakStatement();

    if (verificar(TokenType::CONTINUE))
        return continueStatement();

    return expressionStatement();
}

//=====================================
// BLOCO
//=====================================

ASTNode *Parser::bloco()
{

    consumir(
        TokenType::CHAVE_ABRE,
        "Esperado '{'.");

    std::vector<ASTNode *> comandos;

    while (
        !verificar(TokenType::CHAVE_FECHA) &&
        !terminou())
    {

        comandos.push_back(
            declaracao());
    }

    consumir(
        TokenType::CHAVE_FECHA,
        "Esperado '}'.");

    return new BlockNode(comandos);
}

//=====================================
// IF
//=====================================

ASTNode *Parser::condicional()
{

    bool portugues = estruturaPortugues(TokenType::IF);
    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após if.");

    ASTNode *condicao = expressao();

    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')'.");

    ASTNode *entao = statement();

    ASTNode *senao = nullptr;

    if (verificar(TokenType::ELSE))
    {
        Token t = consumir(TokenType::ELSE);

        if (portugues && t.lexema != "senao")
        {
            throw std::runtime_error(
                "Use 'senao' com 'se'.");
        }

        if (!portugues && t.lexema != "else")
        {
            throw std::runtime_error(
                "Use 'else' com 'if'.");
        }

        senao = statement();
    }

    return new IfNode(
        condicao,
        entao,
        senao);
}

//=====================================
// WHILE
//=====================================

ASTNode *Parser::enquanto()
{

    bool portugues = estruturaPortugues(TokenType::WHILE);

    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após while.");

    ASTNode *condicao = expressao();

    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')'.");

    ASTNode *corpo = statement();

    return new WhileNode(
        condicao,
        corpo);
}

//=====================================
// FOR
//=====================================

ASTNode *Parser::para()
{

    bool portugues = estruturaPortugues(TokenType::FOR);

    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após for.");

    ASTNode *inicializador = nullptr;
    ASTNode *condicao = nullptr;
    ASTNode *incremento = nullptr;

    if (!verificar(TokenType::PONTO_VIRGULA))
    {

        if (aceitar(TokenType::VA) ||
            aceitar(TokenType::LET) ||
            aceitar(TokenType::INS))
        {
            inicializador = variavel();
        }
        else
        {
            inicializador = expressao();
        }
    }

    consumir(TokenType::PONTO_VIRGULA);

    if (!verificar(TokenType::PONTO_VIRGULA))
    {
        condicao = expressao();
    }

    consumir(TokenType::PONTO_VIRGULA);

    if (!verificar(TokenType::PARENTESE_FECHA))
    {
        incremento = expressao();
    }
    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')' após o for.");

    ASTNode *corpo = statement();

    return new ForNode(
        inicializador,
        condicao,
        incremento,
        corpo);
}

//=====================================
// RETURN
//=====================================

ASTNode *Parser::retornar()
{

    consumir(TokenType::RETORNE);

    ASTNode *valor = nullptr;

    if (
        !verificar(TokenType::PONTO_VIRGULA) &&
        !verificar(TokenType::CHAVE_FECHA))
    {
        valor = expressao();
    }

    aceitar(TokenType::PONTO_VIRGULA);

    return new ReturnNode(valor);
}

ASTNode *Parser::expressionStatement()
{
    ASTNode *expr = expressao();

    aceitar(TokenType::PONTO_VIRGULA);

    return expr;
}
// SWITCH
ASTNode *Parser::switchStatement()
{
    bool portugues = estruturaPortugues(TokenType::SWITCH);

    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após switch.");

    ASTNode *valorSwitch = expressao();

    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')'.");

    consumir(
        TokenType::CHAVE_ABRE,
        "Esperado '{'.");

    std::vector<CaseNode *> casos;

    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        bool padrao = false;
        std::vector<ASTNode *> valores;

        // -------------------------
        // default
        // -------------------------

        if (aceitar(TokenType::DEFAULT))
        {
            padrao = true;
        }

        // -------------------------
        // case
        // -------------------------

        else
        {
            consumir(
                TokenType::CASE,
                "Esperado 'case' ou 'default'.");

            valores.push_back(expressao());

            while (aceitar(TokenType::VIRGULA))
            {
                valores.push_back(expressao());
            }
        }

        // -------------------------
        // bloco do case
        // -------------------------

        BlockNode *corpo =
            dynamic_cast<BlockNode *>(bloco());

        if (corpo == nullptr)
        {
            throw std::runtime_error(
                "Esperado um bloco após case/default.");
        }

        casos.push_back(
            new CaseNode(
                valores,
                corpo,
                padrao));
    }

    consumir(
        TokenType::CHAVE_FECHA,
        "Esperado '}' após switch.");

    return new SwitchNode(
        valorSwitch,
        casos);
}

ASTNode *Parser::breakStatement()
{
    consumir(TokenType::BREAK);

    aceitar(TokenType::PONTO_VIRGULA);

    return new BreakNode();
}

ASTNode *Parser::continueStatement()
{
    consumir(TokenType::CONTINUE);

    aceitar(TokenType::PONTO_VIRGULA);

    return new ContinueNode();
}