#pragma once

#include <string>

class BytecodeCompiler
{
public:
    void compilarArquivo(const std::string &arquivoFonte, const std::string &arquivoSaida = "");
    static void validarArquivo(const std::string &arquivo);
};
