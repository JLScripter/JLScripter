#include "frontend/parser/parser.hpp"
#include "diagnostics/runtime_error.hpp"

#include <stdexcept>

//=====================================
// STATEMENTS
//=====================================

ASTNode *Parser::statement()
{
    RecursionGuard guard(profundidadeEstrutural);
    if(contextual(TokenType::THROW))
    {avancar();auto *value=expressao();aceitar(TokenType::PONTO_VIRGULA);return criarNo<ThrowNode>(value);}
    if (verificar(TokenType::TRY) || (contextual(TokenType::TRY)&&proximo(TokenType::CHAVE_ABRE)))
        return tryStatement();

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

ASTNode *Parser::tryStatement()
{
    const Token start = atual(); avancar();
    const bool portuguese = start.lexema == "tente";
    const bool modern = start.lexema == "tenta";
    ASTNode *body = bloco();
    ASTNode *handler = nullptr;
    ASTNode *finalizer = nullptr;
    std::string name;
    if (verificar(TokenType::CATCH) || contextual(TokenType::CATCH))
    {
        if(!modern && !contextual(TokenType::CATCH))validarIdioma(portuguese, atual(), "catch", "capture");
        avancar();
        consumir(TokenType::PARENTESE_ABRE, "Esperado '(' no catch/capture.");
        name = consumir(TokenType::IDENTIFICADOR, "Esperado nome do erro.").lexema;
        consumir(TokenType::PARENTESE_FECHA, "Esperado ')' no catch/capture.");
        handler = bloco();
    }
    if (verificar(TokenType::FINALLY) || contextual(TokenType::FINALLY))
    {
        if(!modern && !contextual(TokenType::FINALLY))validarIdioma(portuguese, atual(), "finally", "finalmente");
        avancar();
        finalizer = bloco();
    }
    if (!handler && !finalizer)
        throw JLRuntimeError(JLErrorCode::SYNTAX, "Linha " + std::to_string(start.linha) + " Coluna " +
            std::to_string(start.coluna) + ": try/tente exige catch/capture ou finally/finalmente.");
    return criarNo<TryNode>(body, name, handler, finalizer);
}

//=====================================
// BLOCO
//=====================================

ASTNode *Parser::bloco()
{
    RecursionGuard guard(profundidadeEstrutural);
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

    return criarNo<BlockNode>(comandos);
}

//=====================================
// IF
//=====================================

ASTNode *Parser::expressaoCondicional()
{
    struct Restore { bool &state; bool value; ~Restore() { state = value; } } restore{contextoCondicional, contextoCondicional};
    contextoCondicional = true;
    return expressao();
}

ASTNode *Parser::condicional()
{

    bool portugues = estruturaPortugues(TokenType::IF);
    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após if.");

    ASTNode *condicao = expressaoCondicional();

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

    return criarNo<IfNode>(
        condicao,
        entao,
        senao);
}

//=====================================
// WHILE
//=====================================

ASTNode *Parser::enquanto()
{

    estruturaPortugues(TokenType::WHILE);

    consumir(
        TokenType::PARENTESE_ABRE,
        "Esperado '(' após while.");

    ASTNode *condicao = expressaoCondicional();

    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')'.");

    ControlContext context(*this, ControlContext::Loop);
    ASTNode *corpo = statement();

    return criarNo<WhileNode>(
        condicao,
        corpo);
}

//=====================================
// FOR
//=====================================

ASTNode *Parser::para()
{

    estruturaPortugues(TokenType::FOR);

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
        condicao = expressaoCondicional();
    }

    consumir(TokenType::PONTO_VIRGULA);

    if (!verificar(TokenType::PARENTESE_FECHA))
    {
        incremento = expressao();
    }
    consumir(
        TokenType::PARENTESE_FECHA,
        "Esperado ')' após o for.");

    ControlContext context(*this, ControlContext::Loop);
    ASTNode *corpo = statement();

    return criarNo<ForNode>(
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

    const auto token = consumir(TokenType::RETORNE);
    if (!contextoFuncao)
        throw JLRuntimeError(JLErrorCode::SYNTAX, "Linha " + std::to_string(token.linha) +
            " Coluna " + std::to_string(token.coluna) + ": return/retorne exige uma funcao.", "return");

    ASTNode *valor = nullptr;

    if (
        !verificar(TokenType::PONTO_VIRGULA) &&
        !verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        valor = expressao();
    }

    aceitar(TokenType::PONTO_VIRGULA);

    return criarNo<ReturnNode>(valor);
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
    estruturaPortugues(TokenType::SWITCH);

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

    ControlContext context(*this, ControlContext::Switch);
    std::vector<CaseNode *> casos;
    bool possuiPadrao = false;

    while (!verificar(TokenType::CHAVE_FECHA) && !terminou())
    {
        bool padrao = false;
        std::vector<ASTNode *> valores;

        // -------------------------
        // default
        // -------------------------

        if (aceitar(TokenType::DEFAULT))
        {
            if (possuiPadrao)
                throw JLRuntimeError(JLErrorCode::SYNTAX, "Linha " + std::to_string(anterior().linha) +
                    " Coluna " + std::to_string(anterior().coluna) + ": switch/escolha aceita apenas um default/padrao.", "switch");
            possuiPadrao = true;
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
            criarNo<CaseNode>(
                valores,
                corpo,
                padrao));
    }

    consumir(
        TokenType::CHAVE_FECHA,
        "Esperado '}' após switch.");

    return criarNo<SwitchNode>(
        valorSwitch,
        casos);
}

ASTNode *Parser::breakStatement()
{
    const auto token = consumir(TokenType::BREAK);
    if (!contextoLoop && !contextoSwitch)
        throw JLRuntimeError(JLErrorCode::SYNTAX, "Linha " + std::to_string(token.linha) +
            " Coluna " + std::to_string(token.coluna) + ": break/pare exige um loop ou switch/escolha na mesma funcao.", "break");

    aceitar(TokenType::PONTO_VIRGULA);

    return criarNo<BreakNode>();
}

ASTNode *Parser::continueStatement()
{
    const auto token = consumir(TokenType::CONTINUE);
    if (!contextoLoop)
        throw JLRuntimeError(JLErrorCode::SYNTAX, "Linha " + std::to_string(token.linha) +
            " Coluna " + std::to_string(token.coluna) + ": continue/continuar exige um loop na mesma funcao.", "continue");

    aceitar(TokenType::PONTO_VIRGULA);

    return criarNo<ContinueNode>();
}
