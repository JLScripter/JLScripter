#include "token.hpp"

Token::Token(
    TokenType tipo,
    const std::string &lexema,
    int linha,
    int coluna)
{
    this->tipo = tipo;
    this->lexema = lexema;
    this->linha = linha;
    this->coluna = coluna;
}

std::string nomeToken(TokenType tipo)
{
    switch (tipo)
    {

#define TOKEN(x)       \
    case TokenType::x: \
        return #x;

        TOKEN(LET)
        TOKEN(VA)
        TOKEN(INS)
        TOKEN(LISTA)

        TOKEN(FUNC)
        TOKEN(RETORNE)

        TOKEN(IF)
        TOKEN(ELSE)

        TOKEN(SWITCH)
        TOKEN(CASE)
        TOKEN(DEFAULT)

        TOKEN(WHILE)
        TOKEN(FOR)

        TOKEN(BREAK)
        TOKEN(CONTINUE)

        TOKEN(IMPORT)
        TOKEN(AS)
        TOKEN(INFO)
        TOKEN(BIBLIOTECA)
        TOKEN(USAR)
        TOKEN(BASE)
        TOKEN(HEADER)
        TOKEN(APELIDO)
        TOKEN(CLASS)
        TOKEN(PRIVADO)

        TOKEN(MOSTRAR)
        TOKEN(CHAT)

        TOKEN(INT)
        TOKEN(FLOAT)
        TOKEN(STR)
        TOKEN(BOOL)

        TOKEN(IDENTIFICADOR)
        TOKEN(NUMERO)
        TOKEN(STRING)

        TOKEN(TRUE)
        TOKEN(FALSE)
        TOKEN(NULL_VALUE)

        TOKEN(MAIS)
        TOKEN(MENOS)
        TOKEN(MULTIPLICACAO)
        TOKEN(DIVISAO)
        TOKEN(MODULO)

        TOKEN(INCREMENTO)
        TOKEN(DECREMENTO)

        TOKEN(ATRIBUICAO)

        TOKEN(MAIS_IGUAL)
        TOKEN(MENOS_IGUAL)
        TOKEN(MULT_IGUAL)
        TOKEN(DIV_IGUAL)
        TOKEN(MOD_IGUAL)

        TOKEN(IGUAL)
        TOKEN(DIFERENTE)

        TOKEN(MAIOR)
        TOKEN(MENOR)

        TOKEN(MAIOR_IGUAL)
        TOKEN(MENOR_IGUAL)

        TOKEN(E_LOGICO)
        TOKEN(OU_LOGICO)
        TOKEN(NEGACAO)

        TOKEN(BIT_AND)
        TOKEN(BIT_OR)
        TOKEN(BIT_XOR)

        TOKEN(SHIFT_ESQUERDA)
        TOKEN(SHIFT_DIREITA)

        TOKEN(PARENTESE_ABRE)
        TOKEN(PARENTESE_FECHA)

        TOKEN(CHAVE_ABRE)
        TOKEN(CHAVE_FECHA)

        TOKEN(COLCHETE_ABRE)
        TOKEN(COLCHETE_FECHA)

        TOKEN(VIRGULA)
        TOKEN(PONTO)
        TOKEN(PONTO_VIRGULA)
        TOKEN(DOIS_PONTOS)

        TOKEN(HASH)

        TOKEN(FIM)
        TOKEN(DESCONHECIDO)

#undef TOKEN

    default:
        return "TOKEN_DESCONHECIDO";
    }
}
