#include "lexer.hpp"

#include <cctype>

Lexer::Lexer(const std::string& codigo)

    : scanner(codigo),
      literals(scanner),
      comments(scanner),
      operators(scanner)

{

}

std::vector<Token> Lexer::analisar()
{

    while(!scanner.terminou())
    {

        // Ignora espaços
        scanner.ignorarEspacos();

        if(scanner.terminou())
            break;

        // Ignora comentários
        if(comments.ignorar())
            continue;

        char c = scanner.atual();

        // ==========================
        // Número
        // ==========================

        if(isdigit(c))
        {

            tokens.push_back(
                literals.numero()
            );

            continue;

        }

        // ==========================
        // Identificador / Keyword
        // ==========================

        if(isalpha(c) || c == '_')
        {

            tokens.push_back(
                literals.identificador()
            );

            continue;

        }

        // ==========================
        // String
        // ==========================

        if(c == '"' ||
           c == '\'' ||
           c == '`')
        {

            tokens.push_back(
                literals.string()
            );

            continue;

        }

        // ==========================
        // Operadores
        // ==========================

        tokens.push_back(
            operators.operador()
        );

    }

    tokens.push_back(

        Token(
            TokenType::FIM,
            "",
            scanner.obterLinha(),
            scanner.obterColuna()
        )

    );

    return tokens;

}