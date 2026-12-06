#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "application/cli/jls_cli.hpp"
#include "application/cli/jls_cli_support.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/argument_parser.hpp"
#include "application/cli/exit_codes.hpp"
#include "diagnostics/jerror.hpp"
#include "diagnostics/runtime_error.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "std/test/test_module.hpp"
#include "tooling/language/inspector.hpp"

#include <algorithm>
#include <cctype>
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

    std::string formatarBlocosStyleCompactos(const std::string &input)
    {
        std::string source = input;
        std::size_t search = 0;
        const auto isWord = [](char value)
        {
            return std::isalnum(static_cast<unsigned char>(value)) || value == '_';
        };
        const auto trim = [](std::string value)
        {
            const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) { return std::isspace(ch); });
            const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) { return std::isspace(ch); }).base();
            return first >= last ? std::string{} : std::string(first, last);
        };

        while (search < source.size())
        {
            const auto keyword = source.find("style", search);
            if (keyword == std::string::npos) break;
            search = keyword + 5;
            if ((keyword > 0 && isWord(source[keyword - 1])) ||
                (search < source.size() && isWord(source[search]))) continue;
            std::size_t cursor = search;
            while (cursor < source.size() && std::isspace(static_cast<unsigned char>(source[cursor]))) ++cursor;
            if (cursor < source.size() && source[cursor] == '(')
            {
                int parentheses = 0;
                char quote = 0;
                bool escaped = false;
                do
                {
                    const char ch = source[cursor++];
                    if (quote)
                    {
                        if (escaped) escaped = false;
                        else if (ch == '\\') escaped = true;
                        else if (ch == quote) quote = 0;
                    }
                    else if (ch == '\'' || ch == '"' || ch == '`') quote = ch;
                    else if (ch == '(') ++parentheses;
                    else if (ch == ')') --parentheses;
                } while (cursor < source.size() && parentheses > 0);
                if (parentheses != 0) continue;
                while (cursor < source.size() && std::isspace(static_cast<unsigned char>(source[cursor]))) ++cursor;
            }
            if (cursor >= source.size() || source[cursor] != '{') continue;
            const std::size_t open = cursor;
            std::size_t close = open + 1;
            int braces = 1;
            bool nested = false;
            char quote = 0;
            bool escaped = false;
            bool lineComment = false;
            bool blockComment = false;
            for (; close < source.size() && braces > 0; ++close)
            {
                const char ch = source[close];
                const char next = close + 1 < source.size() ? source[close + 1] : '\0';
                if (lineComment)
                {
                    if (ch == '\n') lineComment = false;
                    continue;
                }
                if (blockComment)
                {
                    if (ch == '*' && next == '/') { blockComment = false; ++close; }
                    continue;
                }
                if (quote)
                {
                    if (escaped) escaped = false;
                    else if (ch == '\\') escaped = true;
                    else if (ch == quote) quote = 0;
                    continue;
                }
                if (ch == '/' && next == '/') { lineComment = true; ++close; continue; }
                if (ch == '/' && next == '*') { blockComment = true; ++close; continue; }
                if (ch == '\'' || ch == '"' || ch == '`') { quote = ch; continue; }
                if (ch == '{') { ++braces; nested = true; }
                else if (ch == '}') --braces;
            }
            if (braces != 0) continue;
            const std::size_t afterClose = close;
            const std::string body = source.substr(open + 1, afterClose - open - 2);
            if (nested || body.find(';') == std::string::npos) continue;

            std::vector<std::string> declarations;
            std::size_t partStart = 0;
            quote = 0;
            escaped = false;
            for (std::size_t i = 0; i < body.size(); ++i)
            {
                const char ch = body[i];
                if (quote)
                {
                    if (escaped) escaped = false;
                    else if (ch == '\\') escaped = true;
                    else if (ch == quote) quote = 0;
                }
                else if (ch == '\'' || ch == '"' || ch == '`') quote = ch;
                else if (ch == ';')
                {
                    const std::string declaration = trim(body.substr(partStart, i - partStart));
                    if (!declaration.empty()) declarations.push_back(declaration);
                    partStart = i + 1;
                }
            }
            const std::string tail = trim(body.substr(partStart));
            if (!tail.empty()) declarations.push_back(tail);
            if (declarations.size() < 2 || std::any_of(declarations.begin(), declarations.end(), [](const std::string &item)
                { return item.find(':') == std::string::npos && item.find('=') == std::string::npos; })) continue;
            for (auto &declaration : declarations)
            {
                char declarationQuote = 0;
                bool declarationEscape = false;
                for (std::size_t i = 0; i < declaration.size(); ++i)
                {
                    const char ch = declaration[i];
                    if (declarationQuote)
                    {
                        if (declarationEscape) declarationEscape = false;
                        else if (ch == '\\') declarationEscape = true;
                        else if (ch == declarationQuote) declarationQuote = 0;
                    }
                    else if (ch == '\'' || ch == '"' || ch == '`') declarationQuote = ch;
                    else if (ch == ':' || ch == '=')
                    {
                        const std::string name = trim(declaration.substr(0, i));
                        const std::string value = trim(declaration.substr(i + 1));
                        if (!name.empty() && !value.empty()) declaration = name + ": " + value;
                        break;
                    }
                }
            }

            const auto lineStartFound = source.rfind('\n', keyword);
            const std::size_t lineStart = lineStartFound == std::string::npos ? 0 : lineStartFound + 1;
            std::string indent;
            for (std::size_t i = lineStart; i < keyword && (source[i] == ' ' || source[i] == '\t'); ++i)
                indent.push_back(source[i]);
            const std::string newline = source.find("\r\n") != std::string::npos ? "\r\n" : "\n";
            std::size_t headerEnd = open;
            while (headerEnd > keyword + 5 && (source[headerEnd - 1] == ' ' || source[headerEnd - 1] == '\t')) --headerEnd;
            std::string formatted = source.substr(0, headerEnd) + " {" + newline;
            for (std::size_t i = 0; i < declarations.size(); ++i)
                formatted += indent + "    " + declarations[i] + newline;
            formatted += indent + "}" + source.substr(afterClose);
            source = std::move(formatted);
            search = headerEnd + 3;
        }
        return source;
    }

    std::string formatarFonte(const std::string &input)
    {
        const std::string source = formatarBlocosStyleCompactos(input);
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
    const auto parsed=ArgumentParser::parse(std::vector<std::string>(argumentos.begin()+1,argumentos.end()), {{"filter",'\0',true},{"group",'\0',true},{"timeout",'\0',true},{"json",'\0',false}});
    if(!parsed.valid || !parsed.positionals.empty()){TerminalConsole::erro("Uso: jls test [--filter nome] [--group grupo] [--timeout ms] [--json]");return cliExit(CliExitCode::Usage);}
    TestOptions testOptions;testOptions.filter=parsed.value("filter");testOptions.group=parsed.value("group");testOptions.json=parsed.has("json");
    if(parsed.has("timeout")){const auto text=parsed.value("timeout");try{std::size_t consumed=0;const auto timeout=std::stoll(text,&consumed);if(consumed!=text.size()||timeout<1||timeout>120000)throw std::out_of_range("timeout");testOptions.timeoutMs=static_cast<int>(timeout);}catch(const std::exception&){TerminalConsole::erro("Timeout deve ser inteiro 1..120000 ms.");return cliExit(CliExitCode::Usage);}}
    const fs::path pasta = fs::current_path() / "tests";
    if (!fs::exists(pasta))
    {
        TerminalConsole::info("Nenhuma pasta tests/ encontrada.");
        return 0;
    }
    TestModule::reiniciar(testOptions);
    struct TestSessionGuard {~TestSessionGuard(){TestModule::finalizarSessao();}} testSessionGuard;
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
    if(testOptions.json){auto report=TestModule::relatorio();report.objeto->definir("failedFiles",Value::fromNumber(falhasDeArquivo));std::cout<<report.toJson()<<'\n';return totalFalhas==0?0:1;}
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
        catch (const JLRuntimeError &error)
        {
            ++failures;
            JLError::renderizar(JLError::analisar(error, file.u8string()), source);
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
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        std::vector<std::string>(argumentos.begin() + 1, argumentos.end()),
        {{"help", 'h', false}, {"dry-run", '\0', false}, {"apply", '\0', false},
         {"format", '\0', true}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUso:\n  jls fix <arquivo.jls|diretorio> --dry-run|--apply");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls fix\n\nUso:\n  jls fix <arquivo.jls|diretorio> --dry-run|--apply [--format json]\n\n"
                     "Somente correcoes deterministicas verificadas. --dry-run nunca altera arquivos; --apply\n"
                     "rele o arquivo antes de gravar para recusar concorrencia.\n";
        return cliExit(CliExitCode::Success);
    }
    if (parsed.positionals.size() != 1 || parsed.has("dry-run") == parsed.has("apply"))
    {
        TerminalConsole::erro("Informe um caminho e exatamente uma acao: --dry-run ou --apply.");
        return cliExit(CliExitCode::Usage);
    }
    const std::string format = parsed.has("format") ? parsed.value("format") : "text";
    if (format != "text" && format != "json")
    {
        TerminalConsole::erro("Formato deve ser text ou json.");
        return cliExit(CliExitCode::Usage);
    }
    const Value report = jls::inspection::fixes(fs::u8path(parsed.positionals.front()), parsed.has("apply"));
    if (format == "json")
        std::cout << report.toJson() << '\n';
    else
    {
        const auto count = static_cast<std::size_t>(report.objeto->obter("count").numero);
        for (const Value &edit : report.objeto->obter("edits").lista->valores)
            std::cout << (parsed.has("apply") ? "aplicado: " : "proposto: ")
                      << edit.objeto->obter("file").texto << " ["
                      << edit.objeto->obter("start").numero << ", "
                      << edit.objeto->obter("end").numero << "] "
                      << edit.objeto->obter("diagnostic").texto << '\n';
        TerminalConsole::sucesso(std::to_string(count) +
                                 (count == 1 ? " correcao segura." : " correcoes seguras."));
    }
    return cliExit(CliExitCode::Success);
}
