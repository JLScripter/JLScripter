#include "application/cli/jls_cli.hpp"
#include "application/cli/argument_parser.hpp"
#include "application/cli/console.hpp"
#include "application/cli/exit_codes.hpp"
#include "application/cli/terminal.hpp"
#include "runtime/core/list.hpp"
#include "std/cli/cli_module.hpp"
#include "tooling/build/project_manifest.hpp"
#include "tooling/language/inspector.hpp"
#include "tooling/package/package_metadata.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;
namespace {
struct RegisteredCliCommand {
    std::string name;
    std::string entry;
    std::string description;
    std::string version;
    std::string arguments;
};

bool validName(const std::string &name) {
    if (name.empty() || name.size() > 64 || name.front() == '-' ||
        !std::isalnum(static_cast<unsigned char>(name.front())))
        return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_';
    });
}

void requireRegularRegistry(const fs::path &path) {
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (error && error != std::errc::no_such_file_or_directory)
        throw std::runtime_error("CliRegistryError: nao foi possivel verificar o registro.");
    if (error == std::errc::no_such_file_or_directory)
        return;
    if (status.type() != fs::file_type::not_found &&
        (!fs::is_regular_file(status) || fs::is_symlink(status)))
        throw std::runtime_error("CliRegistryError: registro deve ser arquivo normal, nao link.");
}

std::vector<RegisteredCliCommand> readRegistry(const fs::path &path) {
    requireRegularRegistry(path);
    if (!fs::exists(path))
        return {};
    jls::packages::JsonDocument document(jls::packages::readText(path, 1024 * 1024));
    const Value commands = jls::packages::field(document.value, "commands");
    if (commands.tipo != ValueType::LISTA || !commands.lista)
        throw std::runtime_error("CliRegistryError: commands deve ser uma lista.");
    std::vector<RegisteredCliCommand> result;
    for (const Value &item : commands.lista->valores) {
        if (item.tipo != ValueType::OBJECT || !item.objeto)
            throw std::runtime_error("CliRegistryError: registro de comando invalido.");
        RegisteredCliCommand record{
            jls::packages::textField(item, "name", true),
            jls::packages::textField(item, "entry", true),
            jls::packages::textField(item, "description"),
            jls::packages::textField(item, "version"),
            jls::packages::textField(item, "arguments")};
        if (!validName(record.name) || record.entry.empty())
            throw std::runtime_error("CliRegistryError: registro contem nome ou entrada invalida.");
        result.push_back(std::move(record));
    }
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return a.name < b.name;
    });
    for (std::size_t i = 1; i < result.size(); ++i)
        if (result[i - 1].name == result[i].name)
            throw std::runtime_error("CliRegistryError: nome duplicado no registro: " + result[i].name);
    return result;
}

void writeRegistry(const fs::path &path, const fs::path &root,
                   const std::vector<RegisteredCliCommand> &commands) {
    std::string data = "{\"schemaVersion\":1,\"project\":" +
                       jls::packages::quote(root.generic_u8string()) +
                       ",\"commands\":[";
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const auto &item = commands[i];
        if (i)
            data += ',';
        data += "{\"name\":" + jls::packages::quote(item.name) +
                ",\"entry\":" + jls::packages::quote(item.entry) +
                ",\"description\":" + jls::packages::quote(item.description) +
                ",\"version\":" + jls::packages::quote(item.version) +
                ",\"arguments\":" + jls::packages::quote(item.arguments) + "}";
    }
    data += "]}\n";
    fs::create_directories(path.parent_path());
    requireRegularRegistry(path);
    const fs::path temporary = path.parent_path() / (path.filename().u8string() + ".tmp");
    requireRegularRegistry(temporary);
    jls::packages::writeText(temporary, data);
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw std::runtime_error("CliRegistryError: nao foi possivel publicar o registro.");
    }
#else
    std::error_code error;
    fs::rename(temporary, path, error);
    if (error) {
        fs::remove(temporary, error);
        throw std::runtime_error("CliRegistryError: nao foi possivel publicar o registro.");
    }
#endif
}

fs::path containedEntry(const fs::path &root, const std::string &stored) {
    const fs::path candidate = fs::u8path(stored);
    if (candidate.empty() || candidate.is_absolute() || candidate.has_root_name() ||
        candidate.extension() != ".jls")
        throw std::runtime_error("CliRegistryError: entrada deve ser .jls relativa ao projeto.");
    const fs::path canonicalRoot = fs::weakly_canonical(root);
    const fs::path resolved = fs::weakly_canonical(canonicalRoot / candidate);
    const fs::path relative = fs::relative(resolved, canonicalRoot);
    if (relative.empty() || relative.is_absolute() || *relative.begin() == ".." ||
        !fs::is_regular_file(resolved))
        throw std::runtime_error("CliRegistryError: entrada fora do projeto ou inexistente: " + stored);
    return resolved;
}

const RegisteredCliCommand &requireCommand(const std::vector<RegisteredCliCommand> &items,
                                            const std::string &name) {
    const auto found = std::find_if(items.begin(), items.end(), [&](const auto &item) {
        return item.name == name;
    });
    if (found == items.end())
        throw std::runtime_error("CliRegistryError: comando nao registrado: " + name);
    return *found;
}

class CurrentDirectoryGuard {
    fs::path previous;
public:
    explicit CurrentDirectoryGuard(const fs::path &next) : previous(fs::current_path()) {
        fs::current_path(next);
    }
    ~CurrentDirectoryGuard() {
        std::error_code ignored;
        fs::current_path(previous, ignored);
    }
};

void printHelp() {
    std::cout << "jls cli\n\n"
                 "Uso:\n"
                 "  jls cli register <nome> <entrada.jls> [--description texto] [--version x] [--arguments texto]\n"
                 "  jls cli list\n"
                 "  jls cli inspect <nome>\n"
                 "  jls cli run <nome> [-- argumentos]\n"
                 "  jls cli test <nome>\n\n"
                 "O registro fica em .jls/cli-commands.json do projeto atual. Registrar e inspecionar nunca executam a entrada.\n";
}
} // namespace

int JlsCli::cliEngine(const std::vector<std::string> &argumentos) {
    if (argumentos.size() == 1 || argumentos[1] == "--help" || argumentos[1] == "-h" ||
        argumentos[1] == "help") {
        printHelp();
        return cliExit(CliExitCode::Success);
    }
    const auto manifest = ProjectManifest::find();
    if (!manifest)
        throw std::runtime_error("CliRegistryError: execute dentro de um projeto com jls.project.");
    const fs::path root = fs::weakly_canonical(manifest->root);
    const fs::path file = root / ".jls" / "cli-commands.json";
    const std::string action = argumentos[1];
    if (action == "register") {
        const auto parsed = ArgumentParser::parse(
            std::vector<std::string>(argumentos.begin() + 2, argumentos.end()),
            {{"description", 'd', true}, {"version", 'v', true}, {"arguments", 'a', true}});
        if (!parsed.valid || parsed.positionals.size() != 2) {
            TerminalConsole::erro("Uso: jls cli register <nome> <entrada.jls> [--description texto] [--version x] [--arguments texto]");
            return cliExit(CliExitCode::Usage);
        }
        const std::string name = parsed.positionals[0];
        if (!validName(name) || criarRoteador().contains(name)) {
            TerminalConsole::erro("Nome de comando invalido ou reservado: " + name);
            return cliExit(CliExitCode::Usage);
        }
        const fs::path source = containedEntry(root, parsed.positionals[1]);
        jls::inspection::Options options;
        options.deep = true;
        const auto inspection = jls::inspection::inspect(source, options);
        if (!inspection.success)
            throw std::runtime_error("CliRegistryError: a verificacao estatica falhou. Use 'jls check " +
                                     source.u8string() + " --deep' para diagnosticos.");
        auto commands = readRegistry(file);
        if (std::any_of(commands.begin(), commands.end(), [&](const auto &item) { return item.name == name; }))
            throw std::runtime_error("CliRegistryError: comando ja registrado: " + name);
        const fs::path relative = fs::relative(source, root);
        commands.push_back({name, relative.generic_u8string(), parsed.value("description"),
                            parsed.value("version"), parsed.value("arguments")});
        std::sort(commands.begin(), commands.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
        writeRegistry(file, root, commands);
        TerminalConsole::sucesso("Comando registrado: " + name);
        return cliExit(CliExitCode::Success);
    }
    const auto commands = readRegistry(file);
    if (action == "list") {
        if (argumentos.size() != 2) {
            TerminalConsole::erro("Uso: jls cli list");
            return cliExit(CliExitCode::Usage);
        }
        if (commands.empty()) {
            TerminalConsole::info("Nenhum comando registrado neste projeto.");
            return cliExit(CliExitCode::Success);
        }
        for (const auto &item : commands)
            std::cout << item.name << "\t" << item.entry << "\t" << item.description << '\n';
        return cliExit(CliExitCode::Success);
    }
    if (argumentos.size() < 3) {
        TerminalConsole::erro("Uso: jls cli " + action + " <nome>");
        return cliExit(CliExitCode::Usage);
    }
    const auto &command = requireCommand(commands, argumentos[2]);
    const fs::path entry = containedEntry(root, command.entry);
    if (action == "inspect") {
        if (argumentos.size() != 3) {
            TerminalConsole::erro("Uso: jls cli inspect <nome>");
            return cliExit(CliExitCode::Usage);
        }
        jls::inspection::Options options;
        options.deep = true;
        const auto report = jls::inspection::inspect(entry, options);
        std::cout << "Nome: " << command.name << "\nEntrada: " << entry.u8string()
                  << "\nVersao: " << command.version << "\nArgumentos: " << command.arguments
                  << "\nDescricao: " << command.description << "\n\n"
                  << report.report.toJson() << '\n';
        return report.success ? cliExit(CliExitCode::Success) : cliExit(CliExitCode::Failure);
    }
    if (action == "run") {
        std::vector<std::string> programArguments(argumentos.begin() + 3, argumentos.end());
        if (!programArguments.empty() && programArguments.front() == "--")
            programArguments.erase(programArguments.begin());
        jls::inspection::Options options;
        options.deep = true;
        if (!jls::inspection::inspect(entry, options).success)
            throw std::runtime_error("CliRegistryError: a verificacao estatica falhou; comando nao foi executado.");
        CurrentDirectoryGuard directory(root);
        CliModule::definirArgumentos(programArguments);
        return terminal().executarArquivo(entry.u8string());
    }
    if (action == "test") {
        if (argumentos.size() != 3) {
            TerminalConsole::erro("Uso: jls cli test <nome>");
            return cliExit(CliExitCode::Usage);
        }
        CurrentDirectoryGuard directory(root);
        return testar({"test", "--filter", command.name});
    }
    TerminalConsole::erro("Subcomando cli desconhecido: " + action);
    return cliExit(CliExitCode::Usage);
}
