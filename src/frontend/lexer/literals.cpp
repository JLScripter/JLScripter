#include "frontend/lexer/literals.hpp"

#include "runtime/text/string_escape.hpp"
#include <cctype>
#include <stdexcept>

namespace { constexpr size_t maximoLexema = 1024ULL * 1024ULL; }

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

        if (isdigit(static_cast<unsigned char>(scanner.atual())))
        {

            valor += scanner.avancar();
            if (valor.size() > maximoLexema)
                throw std::runtime_error("JL002: literal numerico excede 1 MiB.");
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
    const char aspas=scanner.avancar();
    const bool triple=aspas!='`' && scanner.atual()==aspas && scanner.proximo()==aspas;
    if(triple){scanner.avancar();scanner.avancar();}
    std::string valor;
    bool closed=false;
    while(!scanner.terminou())
    {
        if(scanner.atual()==aspas)
        {
            scanner.avancar();
            if(!triple){closed=true;break;}
            if(scanner.atual()==aspas)
            {
                scanner.avancar();
                if(scanner.atual()==aspas){scanner.avancar();closed=true;break;}
                valor+=aspas;valor+=aspas;
            }
            else valor+=aspas;
        }
        else if(scanner.atual()=='\\')
        {
            scanner.avancar();if(scanner.terminou())break;
            const char code=scanner.avancar();char decoded=0;
            // Preserve historical unknown-escape behavior in source literals.
            // String.unescape is intentionally strict about unknown escapes.
            valor+=jls::text::decodeEscape(code,decoded) ? decoded : code;
        }
        else valor+=scanner.avancar();
        // Check every path, including escape-heavy literals (previously skipped).
        if(valor.size()>maximoLexema)throw std::runtime_error("JL002: string excede o limite seguro de 1 MiB.");
    }
    if(!closed)throw std::runtime_error("String nao finalizada no fim da entrada.");
    return Token(TokenType::STRING,valor,scanner.obterLinha(),scanner.obterColuna());
}

// ==========================================
// IDENTIFICADORES / KEYWORDS
// ==========================================

Token Literals::identificador()
{
    std::string palavra;

    while (!scanner.terminou())
    {
        if (isalnum(static_cast<unsigned char>(scanner.atual())) ||
            scanner.atual() == '_')
        {
            palavra += scanner.avancar();
            if (palavra.size() > maximoLexema)
                throw std::runtime_error("JL002: identificador excede o limite seguro de 1 MiB.");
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
