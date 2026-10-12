#include "tooling/package/package_metadata.hpp"
#include "tooling/package/package_artifact.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"
#include "runtime/modules/module_registry.hpp"
#include "runtime/modules/official_modules.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/json/json_parser.hpp"
#include "diagnostics/runtime_error.hpp"
#include "jls_version.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
namespace jls::packages
{
    namespace
    {
        [[noreturn]] void invalid(const std::string &message) { throw JLRuntimeError(JLErrorCode::PACKAGE_MANIFEST, message, "packages", {}, {}, {}, {}, "Confira o manifesto e a origem do pacote."); }
        void destroy(Value &v)
        {
            if (v.tipo == ValueType::OBJECT && v.objeto)
            {
                for (const auto &item : v.objeto->itens())
                {
                    Value child = item.second;
                    destroy(child);
                }
                delete v.objeto;
            }
            if (v.tipo == ValueType::LISTA && v.lista)
            {
                for (auto &child : v.lista->valores)
                    destroy(child);
                delete v.lista;
            }
        }
        std::string stringsJson(const std::vector<std::string> &values)
        {
            std::string out = "[";
            for (const auto &v : values)
            {
                if (out.size() > 1)
                    out += ",";
                out += quote(v);
            }
            return out + "]";
        }
    }
    JsonDocument::JsonDocument(const std::string &text)
    {
        // Bound nesting before entering the shared recursive parser.
        unsigned depth = 0;
        bool quoted = false, escaped = false;
        for (char c : text)
        {
            if (quoted)
            {
                if (escaped)
                    escaped = false;
                else if (c == '\\')
                    escaped = true;
                else if (c == '"')
                    quoted = false;
                continue;
            }
            if (c == '"')
                quoted = true;
            else if (c == '{' || c == '[')
            {
                if (++depth > 64)
                    invalid("Manifesto excede 64 niveis de JSON.");
            }
            else if (c == '}' || c == ']')
            {
                if (depth)
                    --depth;
            }
        }
        try
        {
            value = jsonParsear(text);
        }
        catch (const std::exception &e)
        {
            invalid(std::string("JSON de pacote invalido: ") + e.what());
        }
    }
    JsonDocument::~JsonDocument() { destroy(value); }
    Value field(const Value &value, const std::string &key)
    {
        if (value.tipo != ValueType::OBJECT || !value.objeto)
            invalid("Esperado objeto JSON no manifesto.");
        return value.objeto->existe(key) ? value.objeto->obter(key) : Value::null();
    }
    std::string textField(const Value &value, const std::string &key, bool required)
    {
        const auto v = field(value, key);
        if (v.tipo == ValueType::NULL_VALUE && !required)
            return {};
        if (v.tipo != ValueType::STRING || (required && v.texto.empty()))
            invalid("Campo '" + key + "' exige texto" + (required ? " nao vazio." : "."));
        if (v.texto.find('\0') != std::string::npos)
            invalid("Campo '" + key + "' contem NUL.");
        return v.texto;
    }
    std::vector<std::string> stringsField(const Value &value, const std::string &key)
    {
        const auto v = field(value, key);
        std::vector<std::string> out;
        if (v.tipo == ValueType::NULL_VALUE)
            return out;
        if (v.tipo != ValueType::LISTA || !v.lista)
            invalid("Campo '" + key + "' exige lista.");
        for (const auto &item : v.lista->valores)
        {
            if (item.tipo != ValueType::STRING || item.texto.empty())
                invalid("Item invalido em '" + key + "'.");
            out.push_back(item.texto);
        }
        return out;
    }
    std::map<std::string, std::string> mapField(const Value &value, const std::string &key)
    {
        const auto v = field(value, key);
        std::map<std::string, std::string> out;
        if (v.tipo == ValueType::NULL_VALUE)
            return out;
        if (v.tipo != ValueType::OBJECT || !v.objeto)
            invalid("Campo '" + key + "' exige objeto.");
        for (const auto &item : v.objeto->itens())
        {
            if (item.second.tipo != ValueType::STRING)
                invalid("Campo '" + key + "' exige valores textuais.");
            out[item.first] = item.second.texto;
        }
        return out;
    }
    std::string readText(const fs::path &file, std::uintmax_t limit)
    {
        requireSafeTree(file);
        std::error_code ec;
        const auto size = fs::file_size(file, ec);
        if (ec || size > limit)
            invalid("Arquivo ausente, inacessivel ou excessivo: " + file.u8string());
        std::ifstream in(file, std::ios::binary);
        if (!in)
            invalid("Nao foi possivel ler: " + file.u8string());
        std::string result((std::istreambuf_iterator<char>(in)), {});
        if (result.size() > limit)
            invalid("Arquivo excedeu o limite durante leitura.");
        if (result.compare(0, 3, "\xEF\xBB\xBF") == 0)
            result.erase(0, 3);
        return result;
    }
    void writeText(const fs::path &file, const std::string &text)
    {
        requireSafeTree(file.parent_path());
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        if (!out || !out.write(text.data(), static_cast<std::streamsize>(text.size())) || !out.flush())
            throw JLRuntimeError(JLErrorCode::PACKAGE_REGISTRATION, "Nao foi possivel gravar: " + file.u8string(), "packages");
    }
    std::string quote(const std::string &value) { return jsonStringificar(Value::fromString(value)); }
    std::string mapJson(const std::map<std::string, std::string> &values)
    {
        std::string out = "{";
        for (const auto &v : values)
        {
            if (out.size() > 1)
                out += ",";
            out += quote(v.first) + ":" + quote(v.second);
        }
        return out + "}";
    }
    void validateName(const std::string &name)
    {
        static const std::regex pattern("^[a-z][a-z0-9_-]{0,63}$");
        if (!std::regex_match(name, pattern))
            invalid("Nome de pacote invalido: " + name);
        requireSafeRelative(name);
    }
    bool isOfficialModule(const std::string &name)
    {
        static const auto names = []
        {
            TimeRuntime time;
            ModuleRegistry registry;
            registrarModulosOficiais(registry, time, {}, {}, {});
            const auto list = registry.nomes(false);
            return std::set<std::string>(list.begin(), list.end());
        }();
        return names.count(name) != 0;
    }
    fs::path projectRoot(const fs::path &start)
    {
        fs::path current = fs::absolute(start.empty() ? fs::current_path() : start).lexically_normal();
        if (fs::is_regular_file(current))
            current = current.parent_path();
        const auto fallback = current;
        while (!current.empty())
        {
            if (fs::exists(current / "jls.json") || fs::exists(current / "jls.project"))
                return current;
            if (current == current.root_path())
                break;
            current = current.parent_path();
        }
        return fallback;
    }
    std::string currentPlatform()
    {
#if defined(__ANDROID__)
        return "android";
#elif defined(_WIN32)
        return "windows";
#elif defined(__APPLE__)
        return "macos";
#elif defined(__linux__)
        return "linux";
#else
        return "unknown";
#endif
    }
    std::string currentArchitecture()
    {
#if defined(__aarch64__) || defined(_M_ARM64)
        return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
        return "x64";
#elif defined(__i386__) || defined(_M_IX86)
        return "x86";
#else
        return "unknown";
#endif
    }
    Package parsePackage(const Value &value, bool distribution)
    {
        Package p;
        p.name = textField(value, "name", true);
        validateName(p.name);
        if (isOfficialModule(p.name))
            invalid("#" + p.name + " e oficial; um pacote nao pode substitui-lo.");
        p.version = textField(value, "version", true);
        versionLess(p.version, p.version);
        p.type = textField(value, "type", true);
        if (p.type != "driver" && p.type != "provider" && p.type != "module" && p.type != "native")
            invalid("Tipo de pacote desconhecido: " + p.type);
        p.integratesWith = textField(value, "integratesWith");
        p.description = textField(value, "description");
        p.author = textField(value, "author");
        p.license = textField(value, "license");
        p.jlsVersion = textField(value, "jlsVersion", true);
        versionMatches(JLS_VERSION, p.jlsVersion);
        p.platforms = stringsField(value, "platforms");
        p.architectures = stringsField(value, "architectures");
        if (p.platforms.empty() || p.architectures.empty())
            invalid("Pacote precisa declarar plataformas e arquiteturas.");
        p.modules = stringsField(value, "modules");
        p.entry = textField(value, "entry");
        p.dependencies = mapField(value, "dependencies");
        p.files = mapField(value, "files");
        for (const auto &dep : p.dependencies)
        {
            validateName(dep.first);
            if (isOfficialModule(dep.first))
                invalid("Dependencia nao pode substituir modulo oficial.");
            versionMatches("0.0.0", dep.second);
        }
        const auto providers = field(value, "provides");
        if (providers.tipo != ValueType::NULL_VALUE)
        {
            if (providers.tipo != ValueType::LISTA || !providers.lista)
                invalid("provides exige lista de objetos.");
            std::set<std::string> ids;
            for (const auto &v : providers.lista->valores)
            {
                Provider spec{textField(v, "id", true), textField(v, "kind", true), textField(v, "entry", true)};
                if (!std::regex_match(spec.id, std::regex("^[a-z][a-z0-9_-]*:[a-z][a-z0-9_-]*$")))
                    invalid("Identificador de provider invalido.");
                if (spec.id.rfind(p.integratesWith + ":", 0) != 0 || !ids.insert(spec.id).second || spec.id.size() > 128)
                    invalid("Identificador de provider invalido/duplicado.");
                validateName(spec.kind);
                requireSafeRelative(spec.entry);
                p.provides.push_back(spec);
            }
        }
        if (p.type == "driver" || p.type == "provider")
        {
            if (!isOfficialModule(p.integratesWith) || p.provides.empty() || !p.modules.empty() || !p.entry.empty())
                invalid("Driver/provider deve integrar biblioteca oficial e declarar apenas providers.");
        }
        else if (!p.integratesWith.empty() || !p.provides.empty())
            invalid("Modulo/nativo nao deve declarar integracao de driver.");
        if (p.type == "module")
        {
            if (p.modules.empty())
                p.modules.push_back(p.name);
            requireSafeRelative(p.entry);
            if (fs::u8path(p.entry).extension() != ".jls")
                invalid("Modulo externo exige entrada .jls.");
            for (const auto &name : p.modules)
            {
                validateName(name);
                if (isOfficialModule(name))
                    invalid("Modulo externo nao pode substituir #" + name + ".");
            }
        }
        else if (!p.modules.empty())
            invalid("Somente pacote module fornece imports externos.");
        if (distribution)
        {
            const auto dist = field(value, "dist");
            p.source = textField(dist, "url", true);
            p.sha256 = textField(dist, "sha256", true);
            const auto size = field(dist, "size");
            if (size.tipo != ValueType::NUMBER || size.numero <= 0 || size.numero > 128.0 * 1024 * 1024 || std::floor(size.numero) != size.numero)
                invalid("Tamanho de pacote invalido (limite 128 MiB).");
            p.size = static_cast<std::uintmax_t>(size.numero);
            if (!std::regex_match(p.sha256, std::regex("^[0-9a-fA-F]{64}$")))
                invalid("SHA-256 obrigatorio e invalido.");
            std::transform(p.sha256.begin(), p.sha256.end(), p.sha256.begin(), [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });
        }
        for (const auto &f : p.files)
        {
            requireSafeRelative(f.first);
            if (!std::regex_match(f.second, std::regex("^[0-9a-f]{64}$")))
                invalid("Hash de arquivo invalido.");
        }
        return p;
    }
    std::string packageJson(const Package &p, bool distribution, bool integrity)
    {
        std::string out = "{\"name\":" + quote(p.name) + ",\"version\":" + quote(p.version) + ",\"type\":" + quote(p.type) + ",\"integratesWith\":" + quote(p.integratesWith) + ",\"description\":" + quote(p.description) + ",\"author\":" + quote(p.author) + ",\"license\":" + quote(p.license) + ",\"jlsVersion\":" + quote(p.jlsVersion) + ",\"entry\":" + quote(p.entry) + ",\"platforms\":" + stringsJson(p.platforms) + ",\"architectures\":" + stringsJson(p.architectures) + ",\"modules\":" + stringsJson(p.modules) + ",\"dependencies\":" + mapJson(p.dependencies) + ",\"provides\":[";
        bool first = true;
        for (const auto &v : p.provides)
        {
            if (!first)
                out += ",";
            first = false;
            out += "{\"id\":" + quote(v.id) + ",\"kind\":" + quote(v.kind) + ",\"entry\":" + quote(v.entry) + "}";
        }
        out += "]";
        if (distribution)
            out += ",\"dist\":{\"url\":" + quote(p.source) + ",\"sha256\":" + quote(p.sha256) + ",\"size\":" + std::to_string(p.size) + "}";
        if (integrity)
            out += ",\"files\":" + mapJson(p.files);
        return out + "}";
    }
    void checkCompatibility(const Package &p)
    {
        if (!versionMatches(JLS_VERSION, p.jlsVersion))
            throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, p.name + "@" + p.version + " requer JLScript " + p.jlsVersion + "; atual: " JLS_VERSION, "packages");
        auto contains = [](const auto &list, const auto &item)
        { return std::find(list.begin(), list.end(), item) != list.end() || std::find(list.begin(), list.end(), "any") != list.end(); };
        if (!contains(p.platforms, currentPlatform()) || !contains(p.architectures, currentArchitecture()))
            throw JLRuntimeError(JLErrorCode::PACKAGE_PLATFORM, p.name + " nao suporta " + currentPlatform() + "/" + currentArchitecture(), "packages");
    }
    std::vector<Package> readLock(const fs::path &root)
    {
        std::vector<Package> result;
        if (!fs::exists(root / "jls.lock"))
            return result;
        JsonDocument doc(readText(root / "jls.lock"));
        const auto schema = field(doc.value, "schemaVersion");
        if (schema.tipo != ValueType::NUMBER || schema.numero != 1)
            invalid("Versao de jls.lock nao suportada.");
        const auto packages = field(doc.value, "packages");
        if (packages.tipo != ValueType::LISTA || !packages.lista)
            invalid("jls.lock deve conter packages.");
        std::set<std::string> names, providers, modules;
        for (const auto &value : packages.lista->valores)
        {
            auto p = parsePackage(value);
            if (!names.insert(p.name).second)
                invalid("Pacote duplicado no lockfile.");
            for (const auto &v : p.provides)
                if (!providers.insert(v.id).second)
                    invalid("Provider duplicado no lockfile.");
            for (const auto &v : p.modules)
                if (!modules.insert(v).second)
                    invalid("Modulo duplicado no lockfile.");
            result.push_back(std::move(p));
        }
        for (const auto &p : result)
            for (const auto &d : p.dependencies)
            {
                auto it = std::find_if(result.begin(), result.end(), [&](const auto &q)
                                       { return q.name == d.first; });
                if (it == result.end() || !versionMatches(it->version, d.second))
                    throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Dependencia ausente/incompativel no lockfile: " + d.first, "packages");
            }
        return result;
    }
    void verifyInstalled(const fs::path &root, const Package &p)
    {
        checkCompatibility(p);
        const auto dir = root / ".jls" / "packages" / p.name;
        if (p.files.empty() || !fs::is_directory(dir))
            throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Pacote ausente/incompleto: " + p.name, "packages", {}, {}, {}, {}, "Execute jls install " + p.name + " --force --yes.");
        requireSafeTree(dir);
        std::size_t count = 0;
        for (const auto &item : fs::recursive_directory_iterator(dir))
            if (item.is_regular_file())
            {
                ++count;
                const auto relative = item.path().lexically_relative(dir).generic_u8string();
                const auto found = p.files.find(relative);
                if (found == p.files.end() || sha256File(item.path()) != found->second)
                    throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Arquivo alterado no pacote " + p.name + ": " + relative, "packages");
            }
        if (count != p.files.size())
            throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Arquivo ausente no pacote " + p.name, "packages");
        JsonDocument installed(readText(dir / "jls-package.json"));
        if (packageJson(parsePackage(installed.value, false), false) != packageJson(p, false))
            throw JLRuntimeError(JLErrorCode::PACKAGE_CORRUPT, "Manifesto instalado diverge do lockfile: " + p.name, "packages");
    }
}
