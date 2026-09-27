#include "literals.hpp"

#include <cctype>

Literals::Literals(Scanner &scanner)
    : scanner(scanner)
{
}

// ==========================================
// NÚMEROS
// ==========================================

Token Literals::numero()
{

    std::string valor;

    bool decimal = false;

    while (!scanner.terminou())
    {

        if (isdigit(scanner.atual()))
        {

            valor += scanner.avancar();
        }

        else if (scanner.atual() == '.' && !decimal)
        {

            decimal = true;

            valor += scanner.avancar();
        }

        else
        {

            break;
        }
    }

    return Token(
        TokenType::NUMERO,
        valor,
        scanner.obterLinha(),
        scanner.obterColuna());
}

// ==========================================
// STRINGS
// ==========================================

Token Literals::string()
{

    char aspas = scanner.avancar();

    std::string valor;

    while (!scanner.terminou())
    {
        if (scanner.atual() == aspas)
            break;

        // Sequencias de escape permitem texto com aspas, como JSON.
        if (scanner.atual() == '\\')
        {
            scanner.avancar();

            if (scanner.terminou())
                break;

            switch (scanner.avancar())
            {
            case 'n': valor += '\n'; break;
            case 'r': valor += '\r'; break;
            case 't': valor += '\t'; break;
            case '\\': valor += '\\'; break;
            case '\"': valor += '\"'; break;
            case '\'': valor += '\''; break;
            default:
                // Mantem escapes desconhecidos de forma previsivel.
                valor += scanner.anterior();
                break;
            }
            continue;
        }

        valor += scanner.avancar();
    }

    if (scanner.atual() == aspas)
        scanner.avancar();

    return Token(
        TokenType::STRING,
        valor,
        scanner.obterLinha(),
        scanner.obterColuna());
}

// ==========================================
// IDENTIFICADORES / KEYWORDS
// ==========================================

Token Literals::identificador()
{
    std::string palavra;

    while (!scanner.terminou())
    {
        if (isalnum(scanner.atual()) ||
            scanner.atual() == '_')
        {
            palavra += scanner.avancar();
        }
        else
        {
            break;
        }
    }

    if (Keywords::existe(palavra))
    {
        return Token(
            Keywords::obter(palavra),
            palavra,
            scanner.obterLinha(),
            scanner.obterColuna());
    }

    return Token(
        TokenType::IDENTIFICADOR,
        palavra,
        scanner.obterLinha(),
        scanner.obterColuna());
}
