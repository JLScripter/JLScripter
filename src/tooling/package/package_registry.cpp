#include "tooling/package/package_registry.hpp"
#include "tooling/package/package_artifact.hpp"
#include "runtime/core/list.hpp"
#include "network/http/client/http_client.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <set>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace jls::packages
{
    namespace
    {
        class JsonRegistry final : public RegistryClient
        {
        public:
            explicit JsonRegistry(std::string value) : source(std::move(value)) {}
            std::vector<Package> catalog() const override
            {
                std::string body;
                const bool remote = source.rfind("https://", 0) == 0;
                if (remote)
                {
                    auto response = HttpClient::obter(source, 4 * 1024 * 1024);
                    if (!response.sucesso() || response.status != 200)
                        throw JLRuntimeError(JLErrorCode::PACKAGE_DOWNLOAD, "Registry HTTPS indisponivel: " + response.erro, "packages");
                    body = std::move(response.corpo);
                }
                else
                    body = readText(fs::u8path(source));
                JsonDocument document(body);
                const auto schema = field(document.value, "schemaVersion");
                if (schema.tipo != ValueType::NUMBER || schema.numero != 1)
                    throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Schema do registry deve ser 1.", "packages");
                const auto entries = field(document.value, "packages");
                if (entries.tipo != ValueType::LISTA || !entries.lista || entries.lista->valores.size() > 4096)
                    throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Catalogo de pacotes invalido/excessivo.", "packages");
                std::vector<Package> result;
                std::set<std::string> unique;
                for (const auto &value : entries.lista->valores)
                {
                    auto p = parsePackage(value);
                    std::string key = p.name + "@" + p.version;
                    for (const auto &s : p.platforms)
                        key += ":" + s;
                    for (const auto &s : p.architectures)
                        key += ":" + s;
                    if (!unique.insert(key).second)
                        throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, "Entrada duplicada no registry: " + p.name, "packages");
                    if (p.source.rfind("https://", 0) != 0)
                    {
                        requireSafeRelative(p.source);
                        if (remote)
                            p.source = source.substr(0, source.rfind('/') + 1) + p.source;
                        else
                            p.source = fs::absolute(fs::u8path(source).parent_path() / fs::u8path(p.source)).lexically_normal().u8string();
                    }
                    result.push_back(std::move(p));
                }
                return result;
            }

        private:
            std::string source;
        };
        fs::path executable()
        {
#ifdef _WIN32
            std::wstring buf(32768, L'\0');
            const auto n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
            if (!n)
                return {};
            buf.resize(n);
            return fs::path(buf);
#elif defined(__linux__)
            std::array<char, 4096> buf;
            const auto n = readlink("/proc/self/exe", buf.data(), buf.size());
            return n > 0 ? fs::path(std::string(buf.data(), n)) : fs::path{};
#else
            return {};
#endif
        }
    }
    std::string registrySource(const fs::path &root, const std::string &explicitSource)
    {
        auto normalize = [&](std::string value)
        {if(value.rfind("https://",0)==0)return value;if(value.find("://")!=std::string::npos)throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST,"Registry exige arquivo local ou HTTPS.","packages");const auto path=fs::u8path(value);return fs::absolute(path.is_relative()?root/path:path).lexically_normal().u8string(); };
        if (!explicitSource.empty())
            return normalize(explicitSource);
        if (const auto value = std::getenv("JLS_PACKAGE_REGISTRY"))
            if (*value)
                return normalize(value);
        if (fs::exists(root / "jls.json"))
        {
            JsonDocument doc(readText(root / "jls.json"));
            const auto configured = textField(doc.value, "registry");
            if (!configured.empty())
                return normalize(configured);
        }
        if (fs::is_regular_file(root / "registry" / "index.json"))
            return (root / "registry" / "index.json").u8string();
        auto current = executable().parent_path();
        for (int i = 0; i < 3 && !current.empty(); ++i, current = current.parent_path())
            if (fs::is_regular_file(current / "registry" / "index.json"))
                return (current / "registry" / "index.json").u8string();
        throw JLRuntimeError(JLErrorCode::PACKAGE_NOT_FOUND, "Nenhum registry configurado.", "packages", {}, {}, {}, {}, "Informe --registry <index.json|https://...> ou JLS_PACKAGE_REGISTRY.");
    }
    PackageRegistry::PackageRegistry(const std::string &source)
    {
        if (!source.empty())
        {
            client = std::make_unique<JsonRegistry>(source);
            packages = client->catalog();
        }
    }
    std::vector<Package> PackageRegistry::resolve(const std::map<std::string, std::string> &roots, const std::vector<Package> &locked, bool update) const
    {
        using Constraints = std::map<std::string, std::vector<std::string>>;
        using Selection = std::map<std::string, Package>;
        Constraints initial;
        for (const auto &root : roots)
            initial[root.first].push_back(root.second);
        std::string detail;
        JLErrorCode errorCode = JLErrorCode::PACKAGE_DEPENDENCY;
        std::size_t budget = 20000;
        std::function<bool(Constraints, Selection, Selection &)> solve = [&](Constraints requirements, Selection selected, Selection &output)
        {
            if (!budget-- || selected.size() > 128)
                throw JLRuntimeError(JLErrorCode::PACKAGE_DEPENDENCY, "Resolvedor excedeu limite de complexidade.", "packages");
            for (const auto &chosen : selected)
                for (const auto &range : requirements[chosen.first])
                    if (!versionMatches(chosen.second.version, range))
                        return false;
            auto next = std::find_if(requirements.begin(), requirements.end(), [&](const auto &item)
                                     { return !selected.count(item.first); });
            if (next == requirements.end())
            {
                std::map<std::string, int> colors;
                std::function<bool(const std::string &)> cycle = [&](const std::string &name)
                {if(colors[name]==1)return true;if(colors[name]==2)return false;colors[name]=1;for(const auto& d:selected.at(name).dependencies)if(cycle(d.first))return true;colors[name]=2;return false; };
                for (const auto &p : selected)
                    if (cycle(p.first))
                    {
                        detail = "Dependencia circular em " + p.first;
                        errorCode = JLErrorCode::PACKAGE_CYCLE;
                        return false;
                    }
                std::set<std::string> providers, modules;
                for (const auto &p : selected)
                {
                    for (const auto &spec : p.second.provides)
                        if (!providers.insert(spec.id).second)
                        {
                            detail = "Providers duplicados: " + spec.id;
                            return false;
                        }
                    for (const auto &name : p.second.modules)
                        if (!modules.insert(name).second)
                        {
                            detail = "Modules duplicados: " + name;
                            return false;
                        }
                }
                output = std::move(selected);
                return true;
            }
            std::vector<Package> candidates;
            bool found = false, matching = false;
            for (const auto &p : packages)
                if (p.name == next->first)
                {
                    found = true;
                    bool match = true;
                    for (const auto &range : next->second)
                        match = versionMatches(p.version, range) && match;
                    if (match)
                    {
                        matching = true;
                        try
                        {
                            checkCompatibility(p);
                            candidates.push_back(p);
                        }
                        catch (const JLRuntimeError &e)
                        {
                            detail = e.what();
                            errorCode = e.code;
                        }
                    }
                }
            std::sort(candidates.begin(), candidates.end(), [](const auto &a, const auto &b)
                      { return versionLess(b.version, a.version); });
            if (!update)
                for (const auto &p : locked)
                    if (p.name == next->first)
                    {
                        bool match = true;
                        for (const auto &range : next->second)
                            match = versionMatches(p.version, range) && match;
                        if (match)
                        {
                            candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const auto &q)
                                                            { return q.version == p.version; }),
                                             candidates.end());
                            candidates.insert(candidates.begin(), p);
                        }
                    }
            if (candidates.empty())
            {
                if (!found)
                {
                    detail = "Pacote nao encontrado: " + next->first;
                    errorCode = JLErrorCode::PACKAGE_NOT_FOUND;
                }
                else if (!matching)
                {
                    detail = "Nenhuma versao atende as restricoes: " + next->first;
                    errorCode = JLErrorCode::PACKAGE_VERSION;
                }
                return false;
            }
            for (const auto &p : candidates)
            {
                auto more = requirements;
                auto choices = selected;
                choices[p.name] = p;
                for (const auto &dep : p.dependencies)
                    more[dep.first].push_back(dep.second);
                if (solve(std::move(more), std::move(choices), output))
                    return true;
            }
            return false;
        };
        Selection chosen;
        if (!solve(initial, {}, chosen))
            throw JLRuntimeError(errorCode, detail.empty() ? "Dependencias possuem versoes incompativeis." : detail, "packages");
        std::vector<Package> result;
        std::set<std::string> emitted;
        std::function<void(const std::string &)> emit = [&](const std::string &name)
        {if(!emitted.insert(name).second)return;for(const auto& d:chosen.at(name).dependencies)emit(d.first);result.push_back(chosen.at(name)); };
        for (const auto &p : chosen)
            emit(p.first);
        return result;
    }
}
