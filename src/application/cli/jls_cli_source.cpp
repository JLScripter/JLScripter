#include "application/cli/jls_cli.hpp"
#include "application/cli/jls_cli_support.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/argument_parser.hpp"
#include "application/cli/exit_codes.hpp"
#include "diagnostics/jerror.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "std/test/test_module.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

using jls::cli::detail::escrever;
using jls::cli::detail::lerArquivoTexto;

namespace
{
    std::vector<fs::path> coletarArquivosJls(const fs::path &input)
    {
        std::error_code error;
        fs::path path = fs::absolute(input, error);
        if (!error)
            path = fs::weakly_canonical(path, error);
        if (error || !fs::exists(path))
            throw std::runtime_error("Caminho nao encontrado: " + input.u8string());
        if (fs::is_regular_file(path))
        {
            if (path.extension() != ".jls")
                throw std::runtime_error("Esperado arquivo .jls: " + path.u8string());
            return {path};
        }
        if (!fs::is_directory(path))
            throw std::runtime_error("Caminho nao e arquivo nem diretorio: " + path.u8string());

        std::vector<fs::path> files;
        fs::recursive_directory_iterator iterator(path, fs::directory_options::skip_permission_denied, error), end;
        while (!error && iterator != end)
        {
            const fs::directory_entry &entry = *iterator;
            const std::string name = entry.path().filename().u8string();
            if (entry.is_directory(error) &&
                (name == ".git" || name == "build" || name == "node_modules" || name == ".jls-cache"))
            {
                iterator.disable_recursion_pending();
            }
            else if (entry.is_regular_file(error) && entry.path().extension() == ".jls")
            {
                files.push_back(entry.path());
            }
            iterator.increment(error);
        }
        if (error)
            throw std::runtime_error("Falha ao percorrer diretorio: " + error.message());
        std::sort(files.begin(), files.end());
        return files;
    }

    std::string formatarFonte(const std::string &source)
    {
        std::string result;
        std::size_t start = 0;
        while (start < source.size())
        {
            const std::size_t newline = source.find('\n', start);
            const bool hasNewline = newline != std::string::npos;
            std::size_t end = hasNewline ? newline : source.size();
            const bool crlf = end > start && source[end - 1] == '\r';
            if (crlf)
                --end;
            while (end > start && (source[end - 1] == ' ' || source[end - 1] == '\t'))
                --end;
            result.append(source, start, end - start);
            if (hasNewline)
                result += crlf ? "\r\n" : "\n";
            start = hasNewline ? newline + 1 : source.size();
        }
        return result;
    }

    void escreverAtomico(const fs::path &path, const std::string &content)
    {
        const fs::path temporary = path.parent_path() / (path.filename().u8string() + ".jlsfmt.tmp");
        escrever(temporary, content);
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            std::error_code ignored;
            fs::remove(temporary, ignored);
            throw std::runtime_error("Nao foi possivel substituir: " + path.u8string());
        }
#else
        std::error_code error;
        fs::rename(temporary, path, error);
        if (error)
            throw std::runtime_error("Nao foi possivel substituir: " + path.u8string());
#endif
    }
}

int JlsCli::testar(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2 && (argumentos[1] == "--help" || argumentos[1] == "-h"))
    {
        ajudaComando("test");
        return 0;
    }
    if (argumentos.size() != 1)
    {
        TerminalConsole::erro("jls test nao aceita argumentos nesta versao.\n\nUso:\n  jls test");
        return cliExit(CliExitCode::Usage);
    }
    const fs::path pasta = fs::current_path() / "tests";
    if (!fs::exists(pasta))
    {
        TerminalConsole::info("Nenhuma pasta tests/ encontrada.");
        return 0;
    }
    TestModule::reiniciar();
    int falhasDeArquivo = 0;
    std::vector<fs::path> arquivos;
    for (const auto &entrada : fs::recursive_directory_iterator(pasta))
    {
        if (!entrada.is_regular_file())
            continue;
        const std::string nome = entrada.path().filename().string();
        if (nome.size() < 9 || nome.compare(nome.size() - 9, 9, ".test.jls") != 0)
            continue;

        // Um arquivo descoberto pelo runner precisa usar a biblioteca oficial
        // de testes. Isso evita executar fixtures de integracao (servidores,
        // processos auxiliares etc.) que apenas adotam o mesmo sufixo.
        std::ifstream conteudo(entrada.path(), std::ios::binary);
        const std::string fonte((std::istreambuf_iterator<char>(conteudo)),
                                std::istreambuf_iterator<char>());
        if (fonte.find("#test") != std::string::npos)
            arquivos.push_back(entrada.path());
    }
    std::sort(arquivos.begin(), arquivos.end());
    if (arquivos.empty())
    {
        TerminalConsole::info("Nenhum arquivo *.test.jls com import #test encontrado.");
        return 0;
    }
    for (const auto &arquivo : arquivos)
    {
        Terminal executor;
        if (executor.executarArquivo(arquivo.string()) != 0)
        {
            ++falhasDeArquivo;
            TerminalConsole::erro("Falha ao executar: " + arquivo.filename().string());
        }
    }
    const TestSummary resultado = TestModule::resumo();
    const int totalFalhas = resultado.falhos + falhasDeArquivo;
    std::cout << "\n"
              << resultado.aprovados << (resultado.aprovados == 1 ? " teste passou" : " testes passaram") << "\n"
              << totalFalhas << (totalFalhas == 1 ? " falhou" : " falharam") << "\n";
    return totalFalhas == 0 ? 0 : 1;
}

int JlsCli::formatar(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"check", '\0', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls fmt --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        ajudaComando("fmt");
        return 0;
    }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Informe um arquivo .jls ou diretorio.\n\nUso:\n  jls fmt [--check] <caminho>");
        return cliExit(CliExitCode::Usage);
    }
    const std::vector<fs::path> files = coletarArquivosJls(fs::u8path(parsed.positionals.front()));
    std::size_t changed = 0;
    for (const fs::path &file : files)
    {
        const std::string source = lerArquivoTexto(file);
        const std::string formatted = formatarFonte(source);
        if (source == formatted)
            continue;
        ++changed;
        if (!parsed.has("check"))
            escreverAtomico(file, formatted);
        std::cout << (parsed.has("check") ? "precisa formatar: " : "formatado: ") << file.u8string() << "\n";
    }
    if (parsed.has("check") && changed != 0)
    {
        std::cerr << changed << (changed == 1 ? " arquivo precisa" : " arquivos precisam") << " de formatacao.\n";
        return cliExit(CliExitCode::Failure);
    }
    TerminalConsole::sucesso(std::to_string(files.size()) + " arquivo(s) verificado(s), " +
                             std::to_string(changed) + " alterado(s).");
    return cliExit(CliExitCode::Success);
}

int JlsCli::analisar(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(tail, {{"help", 'h', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls lint --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        ajudaComando("lint");
        return 0;
    }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Informe um arquivo .jls ou diretorio.\n\nUso:\n  jls lint <caminho>");
        return cliExit(CliExitCode::Usage);
    }
    const std::vector<fs::path> files = coletarArquivosJls(fs::u8path(parsed.positionals.front()));
    std::size_t failures = 0;
    for (const fs::path &file : files)
    {
        const std::string source = lerArquivoTexto(file);
        try
        {
            Lexer lexer(source);
            Parser parser(lexer.analisar());
            parser.analisar();
            if (verbose)
                std::cerr << "[verbose] lint ok: " << file.u8string() << "\n";
        }
        catch (const std::exception &error)
        {
            ++failures;
            const JLErrorDiagnostic diagnostic = JLError::analisar(error.what(), file.u8string());
            JLError::renderizar(diagnostic, source);
        }
    }
    if (failures != 0)
    {
        std::cerr << failures << (failures == 1 ? " arquivo falhou" : " arquivos falharam") << " no lint.\n";
        return cliExit(CliExitCode::Failure);
    }
    TerminalConsole::sucesso("Nenhum erro sintatico em " + std::to_string(files.size()) + " arquivo(s).");
    return cliExit(CliExitCode::Success);
}

int JlsCli::corrigir(const std::vector<std::string> &argumentos)
{
    const std::string arquivo = argumentos.size() >= 2 ? argumentos[1] : "app.jls";
    std::ifstream entrada(arquivo, std::ios::binary);
    if (!entrada)
    {
        TerminalConsole::erro("Arquivo nao encontrado: " + arquivo);
        return 1;
    }

    std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    bool alterado = false;

    if (codigo.find("#htpp") != std::string::npos)
    {
        size_t p = codigo.find("#htpp");
        codigo.replace(p, 5, "#http");
        TerminalConsole::sucesso("Corrigido '#htpp' para '#http'.");
        alterado = true;
    }

    if (alterado)
        escrever(arquivo, codigo);
    else
        TerminalConsole::info("Nenhuma correcao necessaria em " + arquivo);
    return 0;
}
