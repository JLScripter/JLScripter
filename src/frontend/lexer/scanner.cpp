#include "frontend/lexer/scanner.hpp"

#include <stdexcept>

Scanner::Scanner(const std::string& codigo)
{
    constexpr size_t maximoFonte = 16ULL * 1024ULL * 1024ULL;
    if (codigo.size() > maximoFonte)
        throw std::runtime_error("JL002: arquivo-fonte excede o limite seguro de 16 MiB.");
    this->codigo = codigo;

    // Editores e o Windows PowerShell podem gravar UTF-8 com BOM. O marcador
    // e metadado de codificacao, nao faz parte do programa JLScript.
    if (this->codigo.size() >= 3 &&
        static_cast<unsigned char>(this->codigo[0]) == 0xEF &&
        static_cast<unsigned char>(this->codigo[1]) == 0xBB &&
        static_cast<unsigned char>(this->codigo[2]) == 0xBF)
        this->codigo.erase(0, 3);

    posicao = 0;

    linha = 1;

    coluna = 1;
}

char Scanner::atual() const
{
    if (terminou())
        return '\0';

    return codigo[posicao];
}

char Scanner::proximo() const
{
    if (posicao + 1 >= codigo.size())
        return '\0';

    return codigo[posicao + 1];
}

char Scanner::anterior() const
{
    if (posicao == 0)
        return '\0';

    return codigo[posicao - 1];
}

char Scanner::avancar()
{
    if (terminou())
        return '\0';

    char c = codigo[posicao++];

    if (c == '\n')
    {
        linha++;
        coluna = 1;
    }
    else
    {
        coluna++;
    }

    return c;
}

bool Scanner::terminou() const
{
    return posicao >= codigo.size();
}

bool Scanner::combinar(char esperado)
{
    if (terminou())
        return false;

    if (codigo[posicao] != esperado)
        return false;

    avancar();

    return true;
}

void Scanner::ignorarEspacos()
{
    while (!terminou())
    {
        switch (atual())
        {
            case ' ':
            case '\t':
            case '\r':
            case '\n':
                avancar();
                break;

            default:
                return;
        }
    }
}

void Scanner::voltar()
{
    if (posicao == 0)
        return;

    posicao--;

    if (coluna > 1)
        coluna--;
}

void Scanner::definirPosicao(size_t pos)
{
    posicao = pos;
}

int Scanner::obterLinha() const
{
    return linha;
}

int Scanner::obterColuna() const
{
    return coluna;
}

size_t Scanner::obterPosicao() const
{
    return posicao;
}
