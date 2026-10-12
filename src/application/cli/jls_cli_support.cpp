#include "application/cli/jls_cli_support.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;

namespace jls::cli::detail
{
    std::string minusculo(std::string texto)
    {
        for (char &c : texto)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return texto;
    }

    void escrever(const fs::path &arquivo, const std::string &conteudo)
    {
        std::ofstream saida(arquivo, std::ios::binary);
        if (!saida)
            throw std::runtime_error("Nao foi possivel criar: " + arquivo.string());
        saida << conteudo;
    }

    std::string lerArquivoTexto(const fs::path &path)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input)
            throw std::runtime_error("Nao foi possivel ler: " + path.u8string());
        return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    }
}
