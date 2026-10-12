#pragma once

#include <filesystem>
#include <string>

// Shared CLI implementation helpers; this is not part of the public CLI API.
namespace jls::cli::detail
{
    std::string minusculo(std::string texto);
    void escrever(const std::filesystem::path &arquivo, const std::string &conteudo);
    std::string lerArquivoTexto(const std::filesystem::path &path);
}
