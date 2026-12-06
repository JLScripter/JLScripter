#include "application/dev/universal_manifest.hpp"
#include "runtime/modules/library_manifest.hpp"
#include "application/cli/jls_cli.hpp"
#include "application/cli/terminal.hpp"
#include "application/cli/console.hpp"
#include "application/cli/argument_parser.hpp"
#include "application/cli/exit_codes.hpp"
#include "compiler/compiler.hpp"
#include "compiler/bytecode_compiler.hpp"
#include "std/cli/cli_module.hpp"
#include "std/ui/ui_device.hpp"
#include "tooling/build/project_manifest.hpp"
#include "tooling/build/toolchain_manager.hpp"
#include "tooling/build/build_manager.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

int JlsCli::executarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"time", '\0', false}}, true);
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls run --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        ajudaComando("run");
        return 0;
    }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Arquivo nao informado.\n\nUso:\n  jls run <arquivo.jls> [-- argumentos]\n\nUse:\n  jls run --help");
        return cliExit(CliExitCode::Usage);
    }

    fs::path path = fs::u8path(parsed.positionals.front());
    if (path.extension() == ".jlb") path = jls::libraries::entryFor(path);
    if (path.extension() != ".jls")
    {
        TerminalConsole::erro("jls run aceita somente .jls. Bytecode pode ser validado com 'jls verify-bytecode'.");
        return cliExit(CliExitCode::Usage);
    }
    CliModule::definirArgumentos(parsed.programArguments);
    const auto start = std::chrono::steady_clock::now();
    if (verbose)
    {
        std::error_code error;
        const fs::path resolved = fs::absolute(path, error);
        std::cerr << "[verbose] arquivo: " << (error ? path.u8string() : resolved.u8string()) << "\n"
                  << "[verbose] argumentos do programa: " << parsed.programArguments.size() << "\n";
    }
    const int exitCode = terminal().executarArquivo(path.u8string());
    if (parsed.has("time"))
    {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start)
                                 .count();
        std::cerr << "Tempo: " << elapsed << " ms\n";
    }
    return exitCode;
}

int JlsCli::visualizarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"device", '\0', true}, {"dispositivo", '\0', true}, {"platform", '\0', true}, {"sistema", '\0', true}, {"orientation", '\0', true}, {"orientacao", '\0', true}, {"width", '\0', true}, {"largura", '\0', true}, {"height", '\0', true}, {"altura", '\0', true}, {"watch", 'w', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse: jls preview --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls preview\n\nUso:\n  jls preview [app.jls] [--device mobile] [--platform android]\n"
                     "              [--orientation portrait] [--width 390] [--height 844]\n\n"
                     "Abre um Device Preview; não é emulador Android/iOS.\n";
        return 0;
    }
    if (parsed.has("watch"))
    {
        TerminalConsole::erro("PreviewWatchUnavailable: --watch ainda não preserva/recria a janela com segurança. Use jls preview novamente após alterar o arquivo.");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.positionals.size() > 1)
    {
        TerminalConsole::erro("Uso: jls preview [app.jls] [opções]");
        return cliExit(CliExitCode::Usage);
    }
    try
    {
        const auto manifest = ProjectManifest::find();
        const fs::path entry = ProjectManifest::resolveEntry(manifest,
                                                             parsed.positionals.empty() ? std::string{} : parsed.positionals.front());
        if (!fs::is_regular_file(entry))
            throw std::runtime_error("Arquivo não encontrado: " + entry.u8string());
        UIPreviewOverride override;
        override.enabled = true;
        const auto option = [&](const std::string &en, const std::string &pt)
        {
            return parsed.has(en) ? parsed.value(en) : parsed.value(pt);
        };
        std::string device = option("device", "dispositivo");
        std::string platform = option("platform", "sistema");
        std::string orientation = option("orientation", "orientacao");
        if (device.empty() && manifest)
            device = manifest->device;
        if (orientation.empty() && manifest)
            orientation = manifest->orientation;
        if (!device.empty())
            override.device = UIDevices::parseDevice(device);
        if (!platform.empty())
            override.platform = UIDevices::parsePlatform(platform);
        if (!orientation.empty())
            override.orientation = UIDevices::parseOrientation(orientation);
        const std::string width = option("width", "largura"), height = option("height", "altura");
        if (!width.empty())
            override.width = std::stoi(width);
        else if (manifest && manifest->width)
            override.width = manifest->width;
        if (!height.empty())
            override.height = std::stoi(height);
        else if (manifest && manifest->height)
            override.height = manifest->height;
        UIDevices::setPreviewOverride(override);
        const int result = terminal().executarArquivo(entry.u8string());
        UIDevices::clearPreviewOverride();
        return result;
    }
    catch (...)
    {
        UIDevices::clearPreviewOverride();
        throw;
    }
}

int JlsCli::listarTargets(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() > 1 && argumentos[1] != "--help" && argumentos[1] != "-h")
    {
        TerminalConsole::erro("Uso: jls targets");
        return cliExit(CliExitCode::Usage);
    }
    std::cout << "Available JLScript targets\n\n";
    for (const auto &target : ToolchainManager::all())
        std::cout << target.target << "\t" << target.status << "\n";
    return 0;
}

int JlsCli::compilarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"release", '\0', false}, {"debug", '\0', false}, {"output", 'o', true}, {"target", 't', true}, {"verbose", '\0', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls build --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        ajudaComando("build");
        return 0;
    }
    if (parsed.has("release") && parsed.has("debug"))
    {
        TerminalConsole::erro("Use apenas um modo de build: --release ou --debug.");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.positionals.size() > 1)
    {
        TerminalConsole::erro("Uso: jls build [arquivo.jls] [--target windows] [--release|--debug]");
        return cliExit(CliExitCode::Usage);
    }
    const std::string explicitEntry = parsed.positionals.empty() ? std::string{} : parsed.positionals.front();
    auto manifest = ProjectManifest::find(explicitEntry.empty() ? fs::current_path() : fs::u8path(explicitEntry));
    if (UniversalManifest::activeProject) manifest = *UniversalManifest::activeProject;
    else if (auto package = UniversalManifest::load(fs::current_path())) {
        if (explicitEntry.empty() || UniversalManifest::inside(fs::current_path(), fs::absolute(fs::u8path(explicitEntry)))) manifest = package->manifest;
    }
    const bool disc = argumentos.front()=="disc";
    const std::string target = parsed.has("target") ? parsed.value("target") : (disc ? "windows" : (manifest ? manifest->target : std::string{}));
    if (!target.empty())
    {
        if (target != "windows" && target != "windows-x64")
        {
            TerminalConsole::erro("Target não suportado: " + target + ". Use windows ou windows-x64.");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path entry = ProjectManifest::resolveEntry(manifest, explicitEntry);
        const fs::path output = parsed.has("output") ? fs::absolute(fs::u8path(parsed.value("output"))) : fs::path{};
        std::cout << "[ JLScript Build ]\n\nApp: "
                  << (manifest ? manifest->name : entry.stem().u8string())
                  << "\nTarget: " << target
                  << "\nMode: " << (parsed.has("debug") ? "Debug" : "Release") << "\n\n";
        const BuildResult result = BuildManager::build({entry, target,
                                                        parsed.has("debug") ? BuildMode::Debug : BuildMode::Release,
                                                        manifest, parsed.has("verbose") || verbose, output, disc});
        TerminalConsole::sucesso("Build concluído.");
        std::cout << "\nOutput:\n"
                  << result.artifact.u8string() << "\n";
        return 0;
    }
    if (explicitEntry.empty())
    {
        TerminalConsole::erro("Arquivo não informado e nenhum target foi definido em jls.project.");
        return cliExit(CliExitCode::Usage);
    }
    Compiler compilador;
    const fs::path output = compilador.compilarArquivo(
        explicitEntry, parsed.value("output"), !parsed.has("debug"));
    TerminalConsole::sucesso("Compilacao concluida");
    std::cout << "  " << output.u8string() << "\n";
    return 0;
}

int JlsCli::limparBuild(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(tail, {{"all", '\0', false}, {"help", 'h', false}});
    if (!parsed.valid || !parsed.positionals.empty())
    {
        TerminalConsole::erro(parsed.valid ? "Uso: jls clean [--all]" : parsed.error);
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls clean\n\nRemove build/ e .jls/build-cache/. --all também remove dist/.\n";
        return 0;
    }
    const auto manifest = ProjectManifest::find();
    BuildManager::clean(manifest ? manifest->root : fs::current_path(), parsed.has("all"));
    TerminalConsole::sucesso(parsed.has("all") ? "Intermediários e artefatos removidos." : "Intermediários removidos.");
    return 0;
}

int JlsCli::compilarBytecode(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"output", 'o', true}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls compile --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls compile\n\nUso:\n  jls compile <arquivo.jls> [-o <arquivo.jlb>]\n";
        return 0;
    }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Uso: jls compile <arquivo.jls> [-o <arquivo.jlb>]");
        return cliExit(CliExitCode::Usage);
    }
    const std::string arquivo = parsed.positionals.front();
    if (!fs::is_regular_file(fs::u8path(arquivo)))
    {
        TerminalConsole::erro("Arquivo nao encontrado: " + arquivo);
        return cliExit(CliExitCode::Failure);
    }
    BytecodeCompiler compilador;
    compilador.compilarArquivo(arquivo, parsed.value("output"));
    TerminalConsole::sucesso("Bytecode gerado em build/");
    return cliExit(CliExitCode::Success);
}

int JlsCli::verificarBytecode(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2 && (argumentos[1] == "--help" || argumentos[1] == "-h"))
    {
        std::cout << "jls verify-bytecode\n\nUso:\n  jls verify-bytecode <arquivo.jlb>\n";
        return 0;
    }
    if (argumentos.size() != 2)
    {
        TerminalConsole::erro("Uso: jls verify-bytecode <arquivo.jlb>");
        return 2;
    }
    try
    {
        BytecodeCompiler::validarArquivo(argumentos[1]);
        TerminalConsole::sucesso("Bytecode JLSB valido: " + argumentos[1]);
        return 0;
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(erro.what());
        return 1;
    }
}
