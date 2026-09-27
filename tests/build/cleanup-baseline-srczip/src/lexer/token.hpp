#pragma once

#include <string>

enum class TokenType
{
    // ==================================================
    // PALAVRAS-CHAVE
    // ==================================================

    LET,
    VA,
    INS,
    API_TIPO,

    FUNC,
    RETORNE,

    IF,
    ELSE,

    SE,
    SENAO,

    SWITCH,
    CASE,
    DEFAULT,

    ESCOLHA,
    CASO,
    PADRAO,

    WHILE,
    FOR,

    ENQUANTO,
    PARA,

    BREAK,
    CONTINUE,

    IMPORT,
    AS,
    INFO,
    BIBLIOTECA,
    USAR,
    BASE,
    HEADER,
    APELIDO,
    CLASS,
    PRIVADO,

    // ==================================================
    // BIBLIOTECA PADRÃO
    // ==================================================

    MOSTRAR,
    CHAT,

    // ==================================================
    // TIPOS
    // ==================================================

    INT,
    FLOAT,
    STR,
    BOOL,
    LISTA,

    // ==================================================
    // LITERAIS
    // ==================================================

    IDENTIFICADOR,
    NUMERO,
    STRING,

    TRUE,
    FALSE,
    NULL_VALUE,

    // ==================================================
    // OPERADORES
    // ==================================================

    MAIS,
    MENOS,
    MULTIPLICACAO,
    DIVISAO,
    MODULO,

    INCREMENTO,
    DECREMENTO,

    ATRIBUICAO,

    MAIS_IGUAL,
    MENOS_IGUAL,
    MULT_IGUAL,
    DIV_IGUAL,
    MOD_IGUAL,

    // ==================================================
    // COMPARAÇÃO
    // ==================================================

    IGUAL,
    DIFERENTE,

    MAIOR,
    MENOR,

    MAIOR_IGUAL,
    MENOR_IGUAL,

    // ==================================================
    // LÓGICA
    // ==================================================

    E_LOGICO,
    OU_LOGICO,
    NEGACAO,

    // ==================================================
    // BITWISE
    // ==================================================

    BIT_AND,
    BIT_OR,
    BIT_XOR,

    SHIFT_ESQUERDA,
    SHIFT_DIREITA,

    // ==================================================
    // DELIMITADORES
    // ==================================================

    PARENTESE_ABRE,
    PARENTESE_FECHA,

    CHAVE_ABRE,
    CHAVE_FECHA,

    COLCHETE_ABRE,
    COLCHETE_FECHA,

    VIRGULA,
    PONTO,
    PONTO_VIRGULA,
    DOIS_PONTOS,

    HASH,

    // ==================================================
    // ESPECIAIS
    // ==================================================

    FIM,
    DESCONHECIDO
};

class Token
{
public:
    TokenType tipo;

    std::string lexema;

    int linha;

    int coluna;

    Token(
        TokenType tipo,
        const std::string &lexema,
        int linha,
        int coluna);
};

std::string nomeToken(TokenType tipo);
