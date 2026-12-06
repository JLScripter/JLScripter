#include "application/cli/terminal/package_adapters.hpp"
#include "platform/external_process.hpp"

#include <filesystem>
#include <regex>
#include <stdexcept>

namespace jls::shell
{
namespace
{
namespace fs = std::filesystem;
using Words = std::vector<std::string>;

int npm(Words args)
{
    const auto executable = ExternalProcess::localizar({"npm.cmd", "npm"});
    if (executable.empty()) throw std::runtime_error("npm ausente no PATH.");
#ifdef _WIN32
    const auto folder = fs::u8path(executable).parent_path();
    const auto entry = folder / "node_modules" / "npm" / "bin" / "npm-cli.js";
    const auto node = ExternalProcess::localizar({"node"}, {(folder / "node.exe").u8string()});
    if (node.empty() || !fs::is_regular_file(entry))
        throw std::runtime_error("Instale Node.js com a distribuicao npm padrao.");
    args.insert(args.begin(), entry.u8string());
    return ExternalProcess::interativo(node, args);
#else
    return ExternalProcess::interativo(executable, args);
#endif
}

int pip(Words args)
{
    const auto python = ExternalProcess::localizar({"python", "python3"});
    if (python.empty()) throw std::runtime_error("Python ausente no PATH. Ative o ambiente virtual do projeto.");
    args.insert(args.begin(), {"-I", "-m", "pip", "--disable-pip-version-check", "--require-virtualenv"});
    return ExternalProcess::interativo(python, args);
}

void requireNodeProject()
{
    std::error_code error;
    const auto manifest = fs::symlink_status("package.json", error);
    if (error || !fs::is_regular_file(manifest))
        throw std::invalid_argument("Execute no diretorio que contem package.json.");
}
}

bool usesExternalPackageManager(const Words& args)
{
    return args.size() >= 2 && (args[0] == "install" || args[0] == "uninstall" || args[0] == "remove") &&
        (args[1].rfind("npm:", 0) == 0 || args[1].rfind("pip:", 0) == 0);
}

int packageCommand(const Words& args)
{
    if (args == Words{"list", "npm"}) { requireNodeProject(); return npm({"ls", "--depth=0"}); }
    if (args == Words{"list", "pip"}) return pip({"list"});
    const bool offline = args.size() == 3 && args[2] == "--offline";
    if (!usesExternalPackageManager(args) || (args.size() != 2 && !offline) || (offline && args[0] != "install"))
        throw std::invalid_argument("Uso: .pkg <install|remove> <npm:nome[@versao]|pip:nome[==versao]> [--offline] | .pkg list <npm|pip>");
    const bool install = args[0] == "install";
    const auto spec = args[1].substr(4);
    if (spec.size() > 220) throw std::invalid_argument("Nome de pacote demasiado longo.");
    if (args[1].rfind("npm:", 0) == 0)
    {
        const static std::regex name(R"((?:@[a-z0-9][a-z0-9_.-]*/)?[a-z0-9][a-z0-9_.-]*)");
        const auto pos = spec.find('@', 1);
        const auto module = spec.substr(0, pos);
        const static std::regex exact(R"([0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?)");
        if (!std::regex_match(module, name) ||
            (pos != std::string::npos && (!install || !std::regex_match(spec.substr(pos + 1), exact))))
            throw std::invalid_argument("Use nome do npm e, opcionalmente, versao exata. URLs e arquivos locais ficam fora deste adaptador.");
        requireNodeProject();
        Words args{install ? "install" : "uninstall", "--ignore-scripts", "--no-audit", "--no-fund",
                   "--package-lock=true", "--save-exact"};
        if (offline) args.push_back("--offline");
        args.insert(args.end(), {"--", spec});
        return npm(args);
    }

    const static std::regex name(R"([A-Za-z0-9][A-Za-z0-9_.-]*)");
    const auto pos = spec.find("==");
    const static std::regex exact(R"([0-9][A-Za-z0-9.+-]*)");
    if (!std::regex_match(spec.substr(0, pos), name) ||
        (pos != std::string::npos && (!install || !std::regex_match(spec.substr(pos + 2), exact))) || offline)
        throw std::invalid_argument("Use nome pip e, opcionalmente, ==versao. --offline e exclusivo do adaptador npm.");
    if (install) return pip({"install", "--only-binary=:all:", "--", spec});
    return pip({"uninstall", "--", spec});
}
}

