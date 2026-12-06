#include "compiler/compiler.hpp"

#include "compiler/cpp_generator.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "platform/external_process.hpp"
#include "tooling/package/package.hpp"
#include "tooling/package/package_metadata.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/modules/library_manifest.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

fs::path Compiler::compilarArquivo(const std::string &arquivoFonte, const std::string &arquivoSaida, bool release)
{
    std::error_code error;
    fs::path fonte = fs::absolute(fs::u8path(arquivoFonte), error);
    if (!error)
        fonte = fs::weakly_canonical(fonte, error);
    if (error || !fs::is_regular_file(fonte))
        throw std::runtime_error("Arquivo nao encontrado: " + arquivoFonte);
    if (fonte.extension() != ".jls")
        throw std::runtime_error("Build aceita somente arquivo-fonte .jls: " + arquivoFonte);
    const auto packageIssues = PackageManager::verifyProject(fonte);
    if (!packageIssues.empty())
        throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, packageIssues.front(), "build");
    if (!jls::packages::readLock(jls::packages::projectRoot(fonte)).empty())
        throw JLRuntimeError(JLErrorCode::DRIVER_INCOMPATIBLE,
                             "O backend C++ standalone ainda nao incorpora providers instalados.", "build", {}, {}, {}, {},
                             "Use jls build --target windows para empacotar runtime e dependencias verificadas.");
    std::ifstream entrada(fonte, std::ios::binary);
    std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());

    Lexer lexer(codigo);
    Parser parser(lexer.analisar());
    CppGenerator gerador;
    const auto tree = parser.analisar();
    if (!jls::libraries::bindingsFor(fonte, tree).empty())
        throw std::runtime_error("JLBBackendUnavailable: backend C++ ainda não incorpora manifestos .jlb; use jls run ou jls build --target windows.");
    const std::string cpp = gerador.gerar(tree);

    const fs::path pastaBuild = fonte.parent_path() / "build";
    fs::create_directories(pastaBuild);
    const fs::path cppGerado = pastaBuild / (fonte.stem().string() + ".cpp");
    fs::path executavel = arquivoSaida.empty() ? pastaBuild / (fonte.stem().string() + ".exe")
                                               : fs::absolute(fs::u8path(arquivoSaida));
#ifdef _WIN32
    if (executavel.extension().empty())
        executavel += ".exe";
#endif
    if (!executavel.parent_path().empty())
        fs::create_directories(executavel.parent_path());
    std::ofstream saida(cppGerado, std::ios::binary);
    saida << cpp;
    saida.close();

    const std::string gpp = ExternalProcess::localizar({"g++.exe", "g++"});
    if (gpp.empty())
        throw std::runtime_error("g++ nao encontrado no PATH.");
    std::vector<std::string> arguments{"-std=c++20", release ? "-O2" : "-O0", "-fstack-protector-strong"};
    if (!release)
        arguments.push_back("-g");
    arguments.insert(arguments.end(), {cppGerado.u8string(), "-o", executavel.u8string()});
    const ExternalProcessResult resultado = ExternalProcess::executar(
        gpp, arguments, 120000);
    if (!resultado.iniciado || resultado.timedOut || resultado.exitCode != 0)
        throw std::runtime_error("Falha ao compilar o C++ gerado.\n" +
                                 (resultado.stderrText.empty() ? resultado.erro : resultado.stderrText));
    return executavel;
}
