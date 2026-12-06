#include "frontend/lexer/lexer.hpp"

#include <cctype>
#include <stdexcept>
#include <utility>

Lexer::Lexer(const std::string& codigo)

    : scanner(codigo),
      literals(scanner),
      comments(scanner),
      operators(scanner)

{

}

std::vector<Token> Lexer::analisar()
{

    const auto adicionar = [this](Token token, std::size_t inicio, int linha, int coluna)
    {
        token.inicio = inicio;
        token.fim = scanner.obterPosicao();
        token.linhaInicio = linha;
        token.colunaInicio = coluna;
        tokens.push_back(std::move(token));
    };

    while(!scanner.terminou())
    {
        if (tokens.size() >= 1000000)
            throw std::runtime_error("JL002: fonte excede o limite seguro de 1000000 tokens.");

        // Ignora espaços
        scanner.ignorarEspacos();

        if(scanner.terminou())
            break;

        // Ignora comentários
        if(comments.ignorar())
            continue;

        char c = scanner.atual();
        const std::size_t inicio = scanner.obterPosicao();
        const int linha = scanner.obterLinha();
        const int coluna = scanner.obterColuna();

        // ==========================
        // Número
        // ==========================

        if(isdigit(static_cast<unsigned char>(c)))
        {

            adicionar(literals.numero(), inicio, linha, coluna);

            continue;

        }

        // ==========================
        // Identificador / Keyword
        // ==========================

        if(isalpha(static_cast<unsigned char>(c)) || c == '_')
        {

            adicionar(literals.identificador(), inicio, linha, coluna);

            continue;

        }

        // ==========================
        // String
        // ==========================

        if(c == '"' ||
           c == '\'' ||
           c == '`')
        {

            adicionar(literals.string(), inicio, linha, coluna);

            continue;

        }

        // ==========================
        // Operadores
        // ==========================

        adicionar(operators.operador(), inicio, linha, coluna);

    }

    Token fim(TokenType::FIM, "", scanner.obterLinha(), scanner.obterColuna());
    fim.inicio = scanner.obterPosicao();
    fim.fim = scanner.obterPosicao();
    fim.linhaInicio = scanner.obterLinha();
    fim.colunaInicio = scanner.obterColuna();
    tokens.push_back(std::move(fim));

    return tokens;

}
