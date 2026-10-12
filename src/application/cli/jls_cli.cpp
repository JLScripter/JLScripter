#include "application/cli/jls_cli.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/command_router.hpp"
#include "application/cli/exit_codes.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/update/update_notifier.hpp"
#include "tooling/package/manifest.hpp"
#include "tooling/package/package.hpp"
#include "diagnostics/runtime_error.hpp"
#include "jls_version.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

JlsCli::JlsCli()
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::JlsCli(Terminal &terminal) : terminalInstance(&terminal)
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::~JlsCli() = default;

Terminal &JlsCli::terminal()
{
    if (!terminalInstance)
    {
        ownedTerminal = std::make_unique<Terminal>();
        terminalInstance = ownedTerminal.get();
    }
    return *terminalInstance;
}

int JlsCli::run(int argc, char *argv[])
{
    if (argc == 1)
    {
        std::error_code error;
        const fs::path executable = fs::absolute(fs::u8path(argv[0]), error);
        const fs::path sidecar = executable.parent_path() / "jls.app";
        if (!error && fs::is_regular_file(sidecar, error))
        {
            std::ifstream input(sidecar);
            std::string line;
            while (std::getline(input, line))
                if (line.rfind("entry=", 0) == 0)
                    return executar({"run", (executable.parent_path() / fs::u8path(line.substr(6))).u8string()});
            throw std::runtime_error("BuildPackageError: jls.app não define entry.");
        }
    }
    return executar(ConsoleWin32::argumentosUtf8(argc, argv));
}

CommandRouter JlsCli::criarRoteador()
{
    CommandRouter router;
    router.add({"run", {}, "Executa um arquivo JLScript", [this](const auto &args)
                { return executarProjeto(args); }});
    router.add({"preview", {}, "Abre o JLScript Device Preview", [this](const auto &args)
                { return visualizarProjeto(args); }});
    router.add({"targets", {}, "Lista targets de build", [this](const auto &args)
                { return listarTargets(args); }});
    router.add({"clean", {}, "Remove intermediários de build", [this](const auto &args)
                { return limparBuild(args); }});
    router.add({"build", {}, "Compila para executavel nativo", [this](const auto &args)
                { return compilarProjeto(args); }});
    router.add({"compile", {}, "Gera bytecode JLScript", [this](const auto &args)
                { return compilarBytecode(args); }});
    router.add({"verify-bytecode", {}, "Valida bytecode JLScript", [this](const auto &args)
                { return verificarBytecode(args); }});
    router.add({"test", {}, "Executa testes do projeto", [this](const auto &args)
                { return testar(args); }});
    router.add({"fmt", {}, "Formata codigo JLScript", [this](const auto &args)
                { return formatar(args); }});
    router.add({"lint", {}, "Analisa codigo JLScript", [this](const auto &args)
                { return analisar(args); }});
    router.add({"self-update", {}, "Atualiza a linguagem JLScript", [this](const auto &args)
                { return atualizarCli(args); }});
    for (const std::string command : {"install", "uninstall", "update", "list", "search", "info", "packages"})
        router.add({command, {}, "Gerencia dependencias e providers", [this, command](const auto& args) {
            if (command == "update" && args.size() > 1 &&
                (args[1] == "check" || args[1] == "--check" || args[1] == "--background"))
                return atualizarCli(args);
            std::vector<std::string> tail(args.begin()+1,args.end());
            if(verbose)tail.push_back("--verbose");
            return PackageManager().run(command,tail);
        }});
    router.add({"repl", {}, "Abre o terminal interativo", [this](const auto &)
                { terminal().iniciar(); return 0; }});
    router.add({"config", {}, "Configura a CLI", [this](const auto &args)
                { return configCmd(args); }});
    router.add({"new", {}, "Cria um projeto", [this](const auto &args)
                { return novo(args); }});
    router.add({"create", {}, "Cria projeto ou aplicativo", [this](const auto &args)
                { return novo(args); }});
    router.add({"init", {}, "Inicializa um projeto", [this](const auto &args)
                { return iniciarProjeto(args); }});
    router.add({"fix", {}, "Aplica correcoes seguras", [this](const auto &args)
                { return corrigir(args); }});
    router.add({"ai", {}, "Abre ou consulta a JLS AI", [this](const auto &args)
                { return ia(args); }});
    router.add({"doctor", {}, "Verifica o ambiente", [this](const auto &args)
                { return doctor(args); }});
    router.add({"dev", {}, "Ferramentas do checkout de desenvolvimento", [this](const auto &args)
                { return devCmd(args); }});
    router.add({"language", {"linguagem"}, "Cria e executa linguagens do #compiler", [this](const auto &args)
                { return languageCmd(args); }});
    router.add({"selfhost", {}, "Ferramentas de self-hosting da JLScript", [this](const auto &args)
                { return selfhostCmd(args); }});
    return router;
}

int JlsCli::executar(const std::vector<std::string> &argsInput)
{
    std::vector<std::string> argumentos = argsInput;
    while (!argumentos.empty())
    {
        if (argumentos.front() == "--no-color")
        {
            ThemeManager::setNoColor(true);
            argumentos.erase(argumentos.begin());
        }
        else if (argumentos.front() == "--verbose")
        {
            verbose = true;
            argumentos.erase(argumentos.begin());
        }
        else
            break;
    }

    if (argumentos.empty())
    {
        UpdateNotifier::afterCommand();
        terminal().iniciar();
        return 0;
    }

    const std::string &comando = argumentos[0];
    CommandRouter router = criarRoteador();
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "update")
        return atualizarPacote(comando);
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "publish")
        return publicarPacote(comando);
    if (!router.contains(comando) && argumentos.size() == 2 && argumentos[1] == "--version")
    {
        const fs::path fonte = localizarPacote(comando);
        if (fonte.empty())
        {
            TerminalConsole::erro("Pacote nao encontrado: " + comando);
            return 1;
        }
        try
        {
            const PackageInfo pacote = PackageManifest::lerFonte(fonte);
            std::cout << "Nome: " << pacote.nome << "\n";
            std::cout << "Versao: " << pacote.versao << "\n";
            std::cout << "Autor: " << pacote.autor << "\n";
            std::cout << "Descricao: " << pacote.descricao << "\n";
            return 0;
        }
        catch (const std::exception &erro)
        {
            TerminalConsole::erro(std::string("Nao foi possivel ler a versao do pacote: ") + erro.what());
            return 1;
        }
    }
    if (comando == "--version" || comando == "-v" || comando == "version")
    {
        std::cout << "JLScript " JLS_VERSION "\n";
        if (verbose)
            std::cerr << "[verbose] build: " JLS_BUILD << " (" JLS_BUILD_TYPE ")\n"
                      << "[verbose] arch: " JLS_ARCH "\n";
        return 0;
    }
    if (comando == "--help" || comando == "-h" || comando == "help")
    {
        ajuda();
        return 0;
    }
    if (fs::u8path(comando).extension() == ".jls")
    {
        std::vector<std::string> direct{"run"};
        direct.insert(direct.end(), argumentos.begin(), argumentos.end());
        const int result = executarProjeto(direct);
        UpdateNotifier::afterCommand();
        return result;
    }
    if (fs::u8path(comando).extension() == ".jlb")
    {
        TerminalConsole::erro("A execucao de bytecode .jlb ainda nao esta disponivel. Use 'jls verify-bytecode'.");
        return cliExit(CliExitCode::Usage);
    }

    if (router.contains(comando))
    {
        try
        {
            const int result = router.dispatch(comando, argumentos);
            const bool packageCommand = comando == "install" || comando == "uninstall" || comando == "update" || comando == "list" || comando == "search" || comando == "info" || comando == "packages";
            // AI/settings are local-only. Do not launch an implicit network updater.
            if (!packageCommand && comando != "self-update" && comando != "ai" && comando != "config")
                UpdateNotifier::afterCommand();
            return result;
        }
        catch (const JLRuntimeError& error)
        {
            JLError::renderizar(JLError::analisar(error,"<terminal>"),"");
            return cliExit(CliExitCode::Failure);
        }
        catch (const std::exception &error)
        {
            TerminalConsole::erro(error.what());
            return cliExit(CliExitCode::Failure);
        }
    }

    std::string message = "Comando desconhecido: " + comando;
    const std::string suggestion = router.suggestion(comando);
    if (!suggestion.empty())
        message += "\n\nVoce quis dizer:\n  " + suggestion;
    message += "\n\nUse:\n  jls --help";
    TerminalConsole::erro(message);
    return cliExit(CliExitCode::Usage);
}
