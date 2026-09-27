#include "compiler.hpp"

#include "cpp_generator.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"

#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

void Compiler::compilarArquivo(const std::string &arquivoFonte, const std::string &arquivoSaida)
{
    const fs::path fonte(arquivoFonte);
    if (!fs::exists(fonte))
        throw std::runtime_error("Arquivo nao encontrado: " + arquivoFonte);
    std::ifstream entrada(fonte, std::ios::binary);
    std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());

    Lexer lexer(codigo);
    Parser parser(lexer.analisar());
    CppGenerator gerador;
    const std::string cpp = gerador.gerar(parser.analisar());

    const fs::path pastaBuild = fonte.parent_path() / "build";
    fs::create_directories(pastaBuild);
    const fs::path cppGerado = pastaBuild / (fonte.stem().string() + ".cpp");
    const fs::path executavel = arquivoSaida.empty() ? pastaBuild / (fonte.stem().string() + ".exe") : fs::path(arquivoSaida);
    std::ofstream saida(cppGerado, std::ios::binary);
    saida << cpp;
    saida.close();

    const std::string comando = "g++ -std=c++20 -O2 \"" + cppGerado.string() + "\" -o \"" + executavel.string() + "\"";
    std::cout << "Compilando " << fonte.filename().string() << "...\n";
    if (std::system(comando.c_str()) != 0)
        throw std::runtime_error("Falha ao compilar o C++ gerado. Verifique se g++ esta instalado no PATH.");
    std::cout << "[ok] Executavel criado: " << executavel.string() << "\n";
}
