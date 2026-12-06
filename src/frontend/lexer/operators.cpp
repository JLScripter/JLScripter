#include "frontend/lexer/operators.hpp"

Operators::Operators(Scanner &scanner)
    : scanner(scanner)
{
}

Token Operators::operador()
{

    char c = scanner.avancar();

    switch (c)
    {

        // ==========================
        // +
        // ==========================

    case '+':

        if (scanner.combinar('+'))
            return Token(TokenType::INCREMENTO, "++", scanner.obterLinha(), scanner.obterColuna());

        if (scanner.combinar('='))
            return Token(TokenType::MAIS_IGUAL, "+=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::MAIS, "+", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '-':

        if (scanner.combinar('>'))
            return Token(TokenType::ARROW, "->", scanner.obterLinha(), scanner.obterColuna());

        if (scanner.combinar('-'))
            return Token(TokenType::DECREMENTO, "--", scanner.obterLinha(), scanner.obterColuna());

        if (scanner.combinar('='))
            return Token(TokenType::MENOS_IGUAL, "-=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::MENOS, "-", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '*':

        if (scanner.combinar('='))
            return Token(TokenType::MULT_IGUAL, "*=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::MULTIPLICACAO, "*", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '/':

        if (scanner.combinar('='))
            return Token(TokenType::DIV_IGUAL, "/=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::DIVISAO, "/", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '%':

        if (scanner.combinar('='))
            return Token(TokenType::MOD_IGUAL, "%=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::MODULO, "%", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '=':

        if (scanner.combinar('='))
            return Token(TokenType::IGUAL, "==", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::ATRIBUICAO, "=", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '!':

        if (scanner.combinar('='))
            return Token(TokenType::DIFERENTE, "!=", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::NEGACAO, "!", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '<':

        if (scanner.combinar('='))
            return Token(TokenType::MENOR_IGUAL, "<=", scanner.obterLinha(), scanner.obterColuna());

        if (scanner.combinar('<'))
        {
            if (scanner.combinar('<'))
                return Token(TokenType::SHIFT_LEFT, "<<<", scanner.obterLinha(), scanner.obterColuna());
            return Token(TokenType::EXTRACT, "<<", scanner.obterLinha(), scanner.obterColuna());
        }

        return Token(TokenType::MENOR, "<", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '>':

        if (scanner.combinar('='))
            return Token(TokenType::MAIOR_IGUAL, ">=", scanner.obterLinha(), scanner.obterColuna());

        if (scanner.combinar('>'))
        {
            if (scanner.combinar('>'))
                return Token(TokenType::SHIFT_RIGHT, ">>>", scanner.obterLinha(), scanner.obterColuna());
            return Token(TokenType::PIPELINE, ">>", scanner.obterLinha(), scanner.obterColuna());
        }

        return Token(TokenType::MAIOR, ">", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '&':

        if (scanner.combinar('&'))
            return Token(TokenType::E_LOGICO, "&&", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::BIT_AND, "&", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '|':

        if (scanner.combinar('|'))
            return Token(TokenType::OU_LOGICO, "||", scanner.obterLinha(), scanner.obterColuna());

        return Token(TokenType::BIT_OR, "|", scanner.obterLinha(), scanner.obterColuna());

        // ==========================

    case '^':
        return Token(TokenType::BIT_XOR, "^", scanner.obterLinha(), scanner.obterColuna());

    case '(':
        return Token(TokenType::PARENTESE_ABRE, "(", scanner.obterLinha(), scanner.obterColuna());

    case ')':
        return Token(TokenType::PARENTESE_FECHA, ")", scanner.obterLinha(), scanner.obterColuna());

    case '{':
        return Token(TokenType::CHAVE_ABRE, "{", scanner.obterLinha(), scanner.obterColuna());

    case '}':
        return Token(TokenType::CHAVE_FECHA, "}", scanner.obterLinha(), scanner.obterColuna());

    case '[':
        return Token(TokenType::COLCHETE_ABRE, "[", scanner.obterLinha(), scanner.obterColuna());

    case ']':
        return Token(TokenType::COLCHETE_FECHA, "]", scanner.obterLinha(), scanner.obterColuna());

    case ',':
        return Token(TokenType::VIRGULA, ",", scanner.obterLinha(), scanner.obterColuna());

    case '.':
        return Token(TokenType::PONTO, ".", scanner.obterLinha(), scanner.obterColuna());

    case ';':
        return Token(TokenType::PONTO_VIRGULA, ";", scanner.obterLinha(), scanner.obterColuna());

    case ':':
        return Token(TokenType::DOIS_PONTOS, ":", scanner.obterLinha(), scanner.obterColuna());

    case '#':
        return Token(TokenType::HASH, "#", scanner.obterLinha(), scanner.obterColuna());

    case '?':
        return Token(TokenType::QUESTION, "?", scanner.obterLinha(), scanner.obterColuna());

    default:

        return Token(
            TokenType::DESCONHECIDO,
            std::string(1, c),
            scanner.obterLinha(),
            scanner.obterColuna());
    }
}
