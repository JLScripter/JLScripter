#pragma once

#include <filesystem>
#include <string>

class Compiler
{
public:
    std::filesystem::path compilarArquivo(const std::string &arquivoFonte,
                                          const std::string &arquivoSaida = "",
                                          bool release = true);
};
