#include "tooling/package/package.hpp"
#include "tooling/package/package_registry.hpp"
#include "tooling/package/package_transaction.hpp"
#include "tooling/package/package_artifact.hpp"
#include "runtime/core/object.hpp"
#include "std/json/json_parser.hpp"
#include "diagnostics/runtime_error.hpp"
#include "jls_version.hpp"
#include "application/cli/console_win32.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <set>

namespace fs = std::filesystem;
using namespace jls::packages;
namespace
{
    struct Options
    {
        std::string package, registry;
        bool yes = false, dry = false, force = false, verbose = false;
    };
    Options options(const std::vector<std::string> &args)
    {
        Options o;
        for (std::size_t i = 0; i < args.size(); ++i)
        {
            const auto &a = args[i];
            if (a == "--yes" || a == "-y")
                o.yes = true;
            else if (a == "--dry-run")
                o.dry = true;
            else if (a == "--force")
                o.force = true;
            else if (a == "--verbose")
                o.verbose = true;
            else if (a == "--registry" && i + 1 < args.size())
                o.registry = args[++i];
            else if (!a.empty() && a.front() != '-' && o.package.empty())
                o.package = a;
            else
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento desconhecido ou duplicado: " + a, "packages");
        }
        return o;
    }
    std::pair<std::string, std::string> specifier(const std::string &text)
    {
        const auto at = text.find('@');
        const auto name = text.substr(0, at);
        validateName(name);
        return {name, at == std::string::npos ? "latest" : text.substr(at + 1)};
    }
    std::map<std::string, std::string> dependencies(const fs::path &root)
    {
        if (!fs::exists(root / "jls.json"))
            return {};
        JsonDocument document(readText(root / "jls.json"));
        auto result = mapField(document.value, "dependencies");
        for (const auto &d : result)
        {
            validateName(d.first);
            if (isOfficialModule(d.first))
                throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Dependencia nao pode substituir biblioteca oficial: " + d.first, "packages");
            versionMatches("0.0.0", d.second);
        }
        return result;
    }
    std::string manifestText(const fs::path &root, const std::string &original, const std::map<std::string, std::string> &deps, const std::string &registry)
    {
        JsonDocument document(original.empty() ? "{}" : original);
        if (original.empty())
        {
            document.value.objeto->definir("nome", Value::fromString(root.filename().u8string()));
            document.value.objeto->definir("versao", Value::fromString("1.0.0"));
        }
        auto current = field(document.value, "dependencies");
        Object *object = current.tipo == ValueType::OBJECT ? current.objeto : new Object();
        object->limpar();
        for (const auto &d : deps)
            object->definir(d.first, Value::fromString(d.second));
        document.value.objeto->definir("dependencies", Value::fromObject(object));
        if (!registry.empty())
            document.value.objeto->definir("registry", Value::fromString(registry));
        return jsonStringificar(document.value) + "\n";
    }
    bool confirm(const Options &o, bool removal)
    {
        if (o.yes)
            return true;
        std::cout << (removal ? "Deseja continuar? [y/N]: " : "Deseja continuar? [Y/n]: ") << std::flush;
        std::string answer;
        while (ConsoleWin32::lerLinha(answer))
        {
            const auto begin = answer.find_first_not_of(" \t\r");
            answer = begin == std::string::npos ? "" : answer.substr(begin, answer.find_last_not_of(" \t\r") - begin + 1);
            std::transform(answer.begin(), answer.end(), answer.begin(), [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });
            if (answer.empty())
                return !removal;
            if (answer == "y" || answer == "yes" || answer == "sim" || answer == "s")
                return true;
            if (answer == "n" || answer == "no" || answer == "nao" || answer == "não")
                return false;
            std::cout << "Responda y/sim ou n/nao: " << std::flush;
        }
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Confirmacao indisponivel; nenhuma alteracao realizada.", "packages", {}, {}, {}, {}, "Use --yes ou -y em CI e scripts.");
    }
    void print(const Package &p)
    {
        std::cout << p.name << "@" << p.version << "  " << p.type << "  " << (p.integratesWith.empty() ? "externo" : "#" + p.integratesWith) << "\n";
        for (const auto &v : p.provides)
            std::cout << "  fornece " << v.id << " (" << v.kind << ")\n";
    }
}
int PackageManager::run(const std::string &command, const std::vector<std::string> &args)
{
    try
    {
        if (std::find(args.begin(), args.end(), "--help") != args.end())
        {
            std::cout << "jls " << command << " [pacote[@versao]] [--registry index.json] [--yes|-y] [--dry-run] [--force] [--verbose]\n";
            return 0;
        }
        const auto o = options(args);
        const auto root = projectRoot();
        if (fs::exists(root / ".jls" / "transaction") && (o.dry || command == "list" || command == "info" || command == "search"))
            throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Transacao interrompida. Execute jls install --yes para recuperar.", "packages");
        if (fs::exists(root / ".jls" / "transaction"))
        {
            std::cout << "Uma transacao interrompida precisa ser recuperada.\n";
            if (!confirm(o, true))
            {
                std::cout << "Recuperacao cancelada.\n";
                return 0;
            }
            recoverInterrupted(root);
            std::cout << "Estado anterior recuperado. Execute o comando novamente.\n";
            return 0;
        }
        auto installed = readLock(root);
        auto roots = dependencies(root);
        if (command == "list" || command == "packages")
        {
            if (!o.package.empty())
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Uso: jls list", "packages");
            std::cout << "Dependencias do projeto\n";
            for (const auto &p : installed)
            {
                verifyInstalled(root, p);
                print(p);
            }
            if (installed.empty())
                std::cout << "Nenhum pacote instalado.\n";
            return 0;
        }
        if (command == "install" && !o.package.empty())
        {
            const auto name = specifier(o.package).first;
            if (isOfficialModule(name))
            {
                std::cout << "#" << name << " e uma biblioteca oficial e ja faz parte do runtime.\nProcure providers com: jls search " << name << "\n";
                return 0;
            }
            if (name == "sqlite")
            {
                std::cout << "database:sqlite ja esta embutido; use import #database e database.connect(\"sqlite://dados.db\").\n";
                return 0;
            }
        }
        if (command == "search" || command == "info")
        {
            if (o.package.empty())
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Informe o nome: jls " + command + " <pacote>", "packages");
            PackageRegistry registry(registrySource(root, o.registry));
            std::size_t found = 0;
            if (command == "search")
            {
                for (const auto &p : registry.catalog())
                    if (p.name.find(o.package) != std::string::npos || p.description.find(o.package) != std::string::npos || p.integratesWith.find(o.package) != std::string::npos)
                    {
                        print(p);
                        ++found;
                    }
            }
            else
            {
                const auto requested = specifier(o.package);
                const Package *latest = nullptr;
                for (const auto &p : registry.catalog())
                    if (p.name == requested.first && versionMatches(p.version, requested.second) && (!latest || versionLess(latest->version, p.version)))
                        latest = &p;
                if (latest)
                {
                    found = 1;
                    print(*latest);
                    std::cout << "Descricao: " << latest->description << "\nAutor: " << latest->author << "\nLicenca: " << latest->license << "\nJLScript: " << latest->jlsVersion << "\nTamanho: " << latest->size << " bytes\nPlataformas:";
                    for (const auto &p : latest->platforms)
                        std::cout << " " << p;
                    std::cout << "\nArquiteturas:";
                    for (const auto &p : latest->architectures)
                        std::cout << " " << p;
                    std::cout << "\nDependencias: " << mapJson(latest->dependencies) << "\nInstalado: ";
                    const auto it = std::find_if(installed.begin(), installed.end(), [&](const auto &p)
                                                 { return p.name == latest->name; });
                    std::cout << (it == installed.end() ? "nao" : it->version) << "\n";
                }
            }
            if (!found && command == "info")
                throw JLRuntimeError(JLErrorCode::PACKAGE_NOT_FOUND, "Pacote/versao nao encontrado: " + o.package, "packages");
            if (!found)
                std::cout << "Nenhum pacote encontrado.\n";
            return 0;
        }
        if (command != "install" && command != "uninstall" && command != "update")
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Comando de pacotes desconhecido.", "packages");
        const auto snapshotManifest = fs::exists(root / "jls.json") ? readText(root / "jls.json") : std::string{};
        const auto snapshotLock = fs::exists(root / "jls.lock") ? readText(root / "jls.lock") : std::string{};
        std::vector<Package> plan;
        std::string source;
        if (command == "uninstall")
        {
            if (o.package.empty())
                throw JLRuntimeError(JLErrorCode::ARGUMENT, "Uso: jls uninstall <pacote>", "packages");
            const auto name = specifier(o.package).first;
            if (!roots.erase(name))
                throw JLRuntimeError(JLErrorCode::PACKAGE_DEPENDENCY, "Pacote nao e dependencia direta: " + name, "packages", {}, {}, {}, {}, "Remova primeiro o pacote que depende dele.");
            std::set<std::string> reachable;
            std::function<void(const std::string &)> visit = [&](const auto &n)
            {if(!reachable.insert(n).second)return;const auto it=std::find_if(installed.begin(),installed.end(),[&](const auto& p){return p.name==n;});if(it==installed.end())throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT,"Dependencia nao instalada: "+n,"packages");for(const auto& d:it->dependencies)visit(d.first); };
            for (const auto &d : roots)
                visit(d.first);
            if (reachable.count(name))
                throw JLRuntimeError(JLErrorCode::PACKAGE_DEPENDENCY, "Outro pacote ainda depende de " + name, "packages");
            for (const auto &p : installed)
                if (reachable.count(p.name))
                    plan.push_back(p);
                else
                {
                    std::cout << "Remover ";
                    print(p);
                }
            std::cout << "Projetos que usam os providers removidos poderao deixar de funcionar.\n";
        }
        else
        {
            if (!o.package.empty())
            {
                const auto requested = specifier(o.package);
                if (command == "update" && !roots.count(requested.first))
                    throw JLRuntimeError(JLErrorCode::PACKAGE_NOT_FOUND, "Pacote nao e dependencia direta: " + requested.first, "packages");
                if (command == "install")
                    roots[requested.first] = requested.second;
            }
            if (roots.empty())
            {
                std::cout << "Nenhuma dependencia para instalar/atualizar.\n";
                return 0;
            }
            // Locked installs can restore verified artifacts completely offline.
            const bool offline = command == "install" && o.package.empty() && !installed.empty() && o.registry.empty();
            if (!offline)
                source = registrySource(root, o.registry);
            PackageRegistry registry(offline ? "" : source);
            auto requestedRoots = roots;
            if (command == "update" && !o.package.empty())
            {
                const auto target = specifier(o.package).first;
                for (const auto &p : installed)
                    if (p.name != target && requestedRoots.count(p.name))
                        requestedRoots[p.name] = p.version;
            }
            plan = registry.resolve(requestedRoots, installed, command == "update");
            if (command == "install" && !o.package.empty())
            {
                const auto requested = specifier(o.package);
                const auto p = std::find_if(plan.begin(), plan.end(), [&](const auto &q)
                                            { return q.name == requested.first; });
                roots[requested.first] = requested.second == "latest" ? "^" + p->version : requested.second;
            }
            std::cout << "Plano de " << (command == "update" ? "atualizacao" : "instalacao") << "\n";
            for (const auto &p : plan)
            {
                print(p);
                std::cout << "  " << p.size << " bytes; destino .jls/packages/" << p.name << "\n";
                if (p.type != "module")
                    std::cout << "  Atencao: contem componentes nativos.\n";
                if (o.verbose)
                    std::cout << "  SHA256: " << p.sha256 << "\n  Origem: " << p.source << "\n";
            }
        }
        bool changed = o.force || plan.size() != installed.size() || roots != dependencies(root);
        if (!snapshotLock.empty())
        {
            JsonDocument previousLock(snapshotLock);
            changed = changed || mapField(previousLock.value, "dependencies") != roots;
        }
        for (const auto &p : plan)
        {
            const auto it = std::find_if(installed.begin(), installed.end(), [&](const auto &q)
                                         { return q.name == p.name && q.version == p.version && q.sha256 == p.sha256; });
            if (it == installed.end() || !fs::exists(root / ".jls" / "packages" / p.name))
                changed = true;
            else if (!o.force)
                verifyInstalled(root, *it);
        }
        if (o.dry)
        {
            std::cout << "+ manifesto jls.json\n+ lockfile jls.lock\nNenhuma alteracao foi realizada.\n";
            return 0;
        }
        if (!changed)
        {
            for (const auto &p : plan)
                std::cout << p.name << "@" << p.version << " ja esta instalado.\n";
            return 0;
        }
        if (!confirm(o, command == "uninstall"))
        {
            std::cout << "Instalacao " << (command == "uninstall" ? "/ remocao " : "") << "cancelada.\n";
            return 0;
        }
        const auto manifest = manifestText(root, snapshotManifest, roots, source);
        applyPlan(root, plan, manifest, snapshotManifest, snapshotLock, o.force);
        std::cout << "Pacotes, providers, jls.json e jls.lock atualizados com sucesso.\n";
        return 0;
    }
    catch (const JLRuntimeError &)
    {
        throw;
    }
    catch (const std::exception &error)
    {
        throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, error.what(), "packages", {}, {}, {}, {}, "Confira permissoes e arquivos em uso; o backup de transacao foi preservado quando necessario.");
    }
}
std::vector<std::string> PackageManager::verifyProject(const fs::path &start)
{
    std::vector<std::string> errors;
    const auto root = projectRoot(start);
    try
    {
        if (fs::exists(root / ".jls" / "transaction") || fs::exists(root / ".jls" / "install.lock"))
            throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Transacao de pacotes pendente.", "packages");
        const auto deps = dependencies(root);
        const auto packages = readLock(root);
        if (fs::exists(root / "jls.lock"))
        {
            JsonDocument lock(readText(root / "jls.lock"));
            if (mapField(lock.value, "dependencies") != deps)
                throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Raizes do lockfile divergem do manifesto; execute jls install.", "packages");
        }
        if (!deps.empty() && packages.empty())
            throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Dependencias ainda nao instaladas; execute jls install.", "packages");
        for (const auto &d : deps)
        {
            const auto p = std::find_if(packages.begin(), packages.end(), [&](const auto &q)
                                        { return q.name == d.first; });
            if (p == packages.end() || !versionMatches(p->version, d.second))
                throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Manifesto/lock divergentes: " + d.first, "packages");
        }
        for (const auto &p : packages)
            verifyInstalled(root, p);
    }
    catch (const JLRuntimeError &e)
    {
        errors.push_back(JLError::identificador(e.code) + " — " + e.what());
    }
    catch (const std::exception &e)
    {
        errors.push_back(e.what());
    }
    return errors;
}
void PackageManager::bundleProject(const fs::path &start, const fs::path &destination)
{
    const auto root = projectRoot(start);
    const auto issues = verifyProject(root);
    if (!issues.empty())
        throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, issues.front(), "build");
    requireSafeTree(destination / ".jls");
    fs::create_directories(destination);
    for (const auto file : {"jls.json", "jls.lock"})
        if (fs::exists(root / file))
            fs::copy_file(root / file, destination / file, fs::copy_options::overwrite_existing);
    const auto packages = root / ".jls" / "packages";
    if (fs::exists(packages))
    {
        fs::create_directories(destination / ".jls");
        fs::copy(packages, destination / ".jls" / "packages", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
}
