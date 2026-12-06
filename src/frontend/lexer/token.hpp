#pragma once

#include <string>
#include <cstddef>

enum class TokenType
{
    // ==================================================
    // PALAVRAS-CHAVE
    // ==================================================

    LET,
    VA,
    INS,

    FUNC,
    RETORNE,
    ASYNC, AWAIT, THROW,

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
    ARROW,
    QUESTION,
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

    EXTRACT,
    PIPELINE,
    SHIFT_LEFT,
    SHIFT_RIGHT,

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
    DESCONHECIDO,
    TRY,
    CATCH,
    FINALLY
};

class Token
{
public:
    TokenType tipo;

    std::string lexema;

    int linha;

    int coluna;

    // Intervalo UTF-8 [inicio, fim) no source normalizado (BOM removido).
    std::size_t inicio = 0;
    std::size_t fim = 0;
    int linhaInicio = 1;
    int colunaInicio = 1;

    Token(
        TokenType tipo,
        const std::string &lexema,
        int linha,
        int coluna);
};

std::string nomeToken(TokenType tipo);
