#pragma once

#include <string>

class Scanner
{
private:

    std::string codigo;

    size_t posicao;

    int linha;

    int coluna;

public:

    Scanner(const std::string& codigo);

    // Navegação
    char atual() const;
    char proximo() const;
    char anterior() const;

    char avancar();

    bool terminou() const;

    bool combinar(char esperado);

    // Informações
    int obterLinha() const;
    int obterColuna() const;
    size_t obterPosicao() const;

    // Utilidades
    void ignorarEspacos();

    void voltar();

    void definirPosicao(size_t pos);

};