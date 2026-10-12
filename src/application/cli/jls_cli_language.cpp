#include "application/cli/jls_cli.hpp"
#include "application/cli/jls_cli_support.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/exit_codes.hpp"
#include "tooling/language/language_kit.hpp"

#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

using jls::cli::detail::lerArquivoTexto;

int JlsCli::languageCmd(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() < 2 || argumentos[1] == "help" || argumentos[1] == "--help")
    {
        std::cout << "jls language - Language Development Kit\n\n"
                  << "Uso:\n"
                  << "  jls language run <Linguagem> <arquivo>\n"
                  << "  jls language inspect <Linguagem> <arquivo> --tokens\n"
                  << "  jls language doctor <Linguagem>\n\n"
                  << "A definição é produzida por import #compiler e lang.build().\n";
        return 0;
    }

    const std::string sub = argumentos[1];
    if (sub == "run")
    {
        if (argumentos.size() != 4)
        {
            TerminalConsole::erro("Uso: jls language run <Linguagem> <arquivo>");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path source = fs::u8path(argumentos[3]);
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], source);
        return LanguageKit::run(definition, source, std::cout);
    }
    if (sub == "inspect")
    {
        if (argumentos.size() != 5 || argumentos[4] != "--tokens")
        {
            TerminalConsole::erro("Uso: jls language inspect <Linguagem> <arquivo> --tokens");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path source = fs::u8path(argumentos[3]);
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], source);
        const std::string code = lerArquivoTexto(source);
        for (const auto &token : LanguageKit::tokenize(definition, code, source.string()))
            std::cout << token.line << ':' << token.column << "  " << token.type << "  " << token.value << '\n';
        return 0;
    }
    if (sub == "doctor")
    {
        if (argumentos.size() != 3)
        {
            TerminalConsole::erro("Uso: jls language doctor <Linguagem>");
            return cliExit(CliExitCode::Usage);
        }
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], fs::current_path());
        LanguageKit::validate(definition);
        TerminalConsole::sucesso("Linguagem " + definition.name + " válida para backend bytecode.");
        for (const std::string &feature : definition.features)
            TerminalConsole::info(feature + ": " + LanguageKit::featureStatusName(LanguageKit::featureStatus(feature)));
        return 0;
    }
    TerminalConsole::erro("Subcomando language desconhecido: " + sub + ".");
    return cliExit(CliExitCode::Usage);
}

int JlsCli::selfhostCmd(const std::vector<std::string> &argumentos)
{
    const std::string sub = argumentos.size() >= 2 ? argumentos[1] : "status";
    if (sub == "status")
    {
        std::cout << "JLScript Self Hosting\n\n"
                  << "Bootstrap             C++       READY\n"
                  << "Lexer JLScript         C++       READY\n"
                  << "Parser JLScript        C++       READY\n"
                  << "#compiler LDK          Shared    PARTIAL\n"
                  << "MiniLang bytecode VM   C++       READY\n"
                  << "source_info tool       JLS       READY\n"
                  << "Formatter self-host    JLS       PLANNED\n"
                  << "Compiler self-host     JLS       PLANNED\n\n"
                  << "Self-hosting stage: 1 (experimental)\n";
        return 0;
    }
    if (sub == "test")
    {
        fs::path folder = fs::current_path();
        fs::path tool;
        while (!folder.empty())
        {
            const fs::path candidate = folder / "src" / "selfhost" / "tools" / "source_info.jls";
            if (fs::is_regular_file(candidate))
            {
                tool = candidate;
                break;
            }
            if (folder == folder.root_path())
                break;
            folder = folder.parent_path();
        }
        if (tool.empty())
        {
            TerminalConsole::erro("Ferramenta self-host source_info.jls não encontrada a partir do diretório atual.");
            return 1;
        }
        TerminalConsole::info("Executando ferramenta oficial escrita em JLScript: " + tool.string());
        const fs::path previous = fs::current_path();
        fs::current_path(folder);
        try
        {
            const int result = terminal().executarArquivo(tool.string());
            fs::current_path(previous);
            return result;
        }
        catch (...)
        {
            fs::current_path(previous);
            throw;
        }
    }
    TerminalConsole::erro("Uso: jls selfhost [status|test]");
    return cliExit(CliExitCode::Usage);
}
