#include "runtime/modules/library_manifest.hpp"
#include "std/ui/ui_dist_session.hpp"
#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "runtime/modules/integration_registry.hpp"
#include "runtime/core/module.hpp"
#include "tooling/package/package_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

Value Interpreter::visitarImport(
    ImportNode *node)
{
    if (node->pacote.empty()) throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Import exige um nome de modulo ou caminho nao vazio.", "import");
    // Restricted AI subprocesses cannot import source, packages or I/O modules.
    if (restrictedExecution && node->pacote != "#math" && node->pacote != "#calc" && node->pacote != "#json")
        throw std::runtime_error("Execucao restrita da IA: import permitido somente para #calc/#math e #json; acesso externo bloqueado.");
    const bool hasJlsExtension = node->pacote.size() >= 4 &&
                                 node->pacote.compare(node->pacote.size() - 4, 4, ".jls") == 0;
    const bool sourceImport = !node->pacote.empty() &&
                              (hasJlsExtension || std::filesystem::u8path(node->pacote).extension() == ".jlb" || node->pacote.front() == '.' ||
                               node->pacote.find('/') != std::string::npos || node->pacote.find('\\') != std::string::npos);
    if (sourceImport)
        return importarFonte(node);

    Value valor;
    if (!node->pacote.empty() && node->pacote.front() != '#' && !jls::packages::isOfficialModule(node->pacote))
    {
        if (!moduleRegistry.possui(node->pacote, false))
        {
            const auto provider = jls::packages::IntegrationRegistry::module(node->pacote);
            if (!provider)
                throw JLRuntimeError(JLErrorCode::MODULE_NOT_FOUND, "Modulo externo nao instalado: " + node->pacote, "import", {}, {}, {}, {}, "Execute jls install " + node->pacote + ".");
            moduleRegistry.registrar(node->pacote, {}, [this, name = node->pacote, entry = provider->entry]
                                     { return carregarPacote(name, entry); }, false);
        }
        valor = Value::fromModule(moduleRegistry.resolver(node->pacote));
    }
    else
        valor = Value::fromModule(moduleResolver.carregar(node->pacote));

    std::string nomeLocal = node->apelido.empty() ? (node->pacote.front() == '#' ? node->pacote.substr(1) : node->pacote) : node->apelido;
    // A legacy import may replace the native Core binding with the #fs module,
    // including `import #file como arquivo`. User-defined names still conflict.
    const bool fileImport=node->pacote=="#file"||node->pacote=="#fs";
    bool nativeFileBinding=false;
    if(fileImport && (nomeLocal=="file"||nomeLocal=="arquivo") && escopoAtual->existe(nomeLocal)) {
        const auto previous=escopoAtual->obter(nomeLocal);
        nativeFileBinding=previous.tipo==ValueType::MODULE &&
            (previous.modulo==moduleRegistry.resolver("arquivo")||previous.modulo==valor.modulo);
    }
    bool sameModuleBinding = false;
    if (escopoAtual->existe(nomeLocal))
    {
        const auto previous = escopoAtual->obter(nomeLocal);
        sameModuleBinding = previous.tipo == ValueType::MODULE && previous.modulo == valor.modulo;
    }
    if (escopoAtual->existe(nomeLocal) && !nativeFileBinding && !sameModuleBinding)
        throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "O nome importado '" + nomeLocal + "' ja esta em uso.", "import");
    if (!node->pacote.empty() && node->pacote.front()=='#') {
        const auto warning=moduleRegistry.avisoDeprecacao(node->pacote.substr(1));
        if(!warning.empty())std::cerr<<warning<<'\n';
    }
    escopoAtual->definir(nomeLocal, valor);
    return valor;
}

std::unique_ptr<Module> Interpreter::carregarPacote(const std::string &name, const std::filesystem::path &entry, bool captureSource)
{
    const auto source = jls::packages::readText(entry);
    if (captureSource) UIWeb::captureSource(entry, source);
    Lexer lexer(source);
    Parser parser(lexer.analisar());
    const auto tree = parser.analisar();
    adotarNos(parser.liberarNos());
    auto scope = std::make_shared<Scope>(&global);
    Scope *previous = escopoAtual;
    escopoAtual = scope.get();
    auto previousImports = std::move(importedSources);
    importedSources.clear();
    struct ImportSetGuard {
        std::unordered_set<std::string>& current;
        std::unordered_set<std::string> previous;
        ~ImportSetGuard() {current.swap(previous);}
    } importGuard{importedSources,std::move(previousImports)};
    try
    {
        executar(tree, entry.u8string());
        auto result = std::make_unique<Module>(name);
        for (const auto &key : scope->nomesLocais())
            result->definir(key, scope->obter(key), !key.empty() && key.front() == '_');
        packageScopes.push_back(std::move(scope));
        escopoAtual = previous;
        return result;
    }
    catch (...)
    {
        escopoAtual = previous;
        throw;
    }
}

Value Interpreter::visitarImportList(ImportListNode *node)
{
    Value resultado = Value::null();
    for (ImportNode *item : node->imports)
        resultado = visitarImport(item);
    return resultado;
}

Value Interpreter::importarFonte(ImportNode *node)
{
    namespace fs = std::filesystem;

    fs::path path = fs::u8path(node->pacote);
    if (path.is_relative())
        path = (sourceStack.empty() ? fs::current_path() : sourceStack.back().parent_path()) / path;

    std::error_code error;
    path = fs::weakly_canonical(fs::absolute(path, error), error);
    if (error || !fs::is_regular_file(path))
        throw JLRuntimeError(JLErrorCode::FILE_NOT_FOUND, "Arquivo importado nao encontrado: " + node->pacote, "import");
    if (path.extension() == ".jlb") {
        if (!node->apelido.empty()) throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Manifesto JLB define seus proprios aliases.", "import");
        for (const auto &binding : jls::libraries::explicitBindings(path)) {
            ImportNode item("#"+binding.module,binding.alias);
            visitarImport(&item);
        }
        return Value::null();
    }
    if (path.extension() != ".jls")
        throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Import de fonte exige um arquivo .jls: " + path.u8string(), "import");

    const std::string key = path.u8string();
    if (std::find(sourceStack.begin(), sourceStack.end(), path) != sourceStack.end())
        throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Import circular detectado em: " + key, "import");
    // Aliased imports use their own module scope and a per-interpreter cache.
    // Unaliased imports retain the historical shared-scope behavior.
    if (!node->apelido.empty()) {
        const auto registryKey = "@source:" + key;
        if (escopoAtual->existe(node->apelido)) {
            const auto previous = escopoAtual->obter(node->apelido);
            if (previous.tipo == ValueType::MODULE && moduleRegistry.possui(registryKey, false)
                && previous.modulo == moduleRegistry.resolver(registryKey)) return previous;
            throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "Alias ja em uso: " + node->apelido, "import");
        }
        if (!moduleRegistry.possui(registryKey, false))
            moduleRegistry.registrar(registryKey, {}, [this, path] {return carregarPacote(path.stem().u8string(), path, true);}, false);
        auto module = Value::fromModule(moduleRegistry.resolver(registryKey));
        escopoAtual->definir(node->apelido, module);
        return module;
    }
    if (importedSources.find(key) != importedSources.end())
        return Value::null();

    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw JLRuntimeError(JLErrorCode::FILE_NOT_FOUND, "Nao foi possivel ler o arquivo importado: " + key, "import");
    const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    UIWeb::captureSource(path, source);
    try
    {
        Lexer lexer(source);
        Parser parser(lexer.analisar());
        std::vector<ASTNode *> tree = parser.analisar();
        adotarNos(parser.liberarNos());
        Value result = executar(tree, key);
        importedSources.insert(key);
        return result;
    }
    catch (const JLRuntimeError &)
    {
        throw;
    }
    catch (const std::exception &exception)
    {
        throw std::runtime_error("Falha no import '" + key + "': " + exception.what());
    }
}
