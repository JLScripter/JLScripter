#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "runtime/modules/integration_registry.hpp"
#include "runtime/core/module.hpp"
#include "tooling/package/package_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

Value Interpreter::visitarImport(
    ImportNode *node)
{
    const bool hasJlsExtension = node->pacote.size() >= 4 &&
                                 node->pacote.compare(node->pacote.size() - 4, 4, ".jls") == 0;
    const bool sourceImport = !node->pacote.empty() &&
                              (hasJlsExtension || node->pacote.front() == '.' ||
                               node->pacote.find('/') != std::string::npos || node->pacote.find('\\') != std::string::npos);
    if (sourceImport)
        return importarFonte(node);

    Value valor;
    if(!node->pacote.empty() && node->pacote.front() != '#' && !jls::packages::isOfficialModule(node->pacote)) {
        if(!moduleRegistry.possui(node->pacote,false)) {
            const auto provider = jls::packages::IntegrationRegistry::module(node->pacote);
            if(!provider)throw JLRuntimeError(JLErrorCode::MODULE_NOT_FOUND,"Modulo externo nao instalado: "+node->pacote,"import",{}, {}, {}, {},"Execute jls install "+node->pacote+".");
            moduleRegistry.registrar(node->pacote,{},[this, name=node->pacote, entry=provider->entry] { return carregarPacote(name,entry); },false);
        }
        valor=Value::fromModule(moduleRegistry.resolver(node->pacote));
    }else valor = Value::fromModule(moduleResolver.carregar(node->pacote));

    std::string nomeLocal = node->apelido.empty() ? (node->pacote.front()=='#'?node->pacote.substr(1):node->pacote) : node->apelido;
    if (escopoAtual->existe(nomeLocal) && !(node->apelido.empty() && nomeLocal == "system"))
        throw std::runtime_error("O nome importado '" + nomeLocal + "' já está em uso.");
    escopoAtual->definir(nomeLocal, valor);
    return valor;
}

std::unique_ptr<Module> Interpreter::carregarPacote(const std::string& name,const std::filesystem::path& entry)
{
    const auto source=jls::packages::readText(entry);
    Lexer lexer(source);Parser parser(lexer.analisar());const auto tree=parser.analisar();adotarNos(parser.liberarNos());
    auto scope=std::make_shared<Scope>(&global);Scope* previous=escopoAtual;escopoAtual=scope.get();
    try {
        executar(tree,entry.u8string());
        auto result=std::make_unique<Module>(name);
        for(const auto& key:scope->nomesLocais())result->definir(key,scope->obter(key),!key.empty() && key.front()=='_');
        packageScopes.push_back(std::move(scope));escopoAtual=previous;return result;
    }catch(...){escopoAtual=previous;throw;}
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
    if (!node->apelido.empty())
        throw std::runtime_error("Import de arquivo .jls compartilha o escopo atual e nao aceita alias.");

    fs::path path = fs::u8path(node->pacote);
    if (path.is_relative())
        path = (sourceStack.empty() ? fs::current_path() : sourceStack.back().parent_path()) / path;

    std::error_code error;
    path = fs::weakly_canonical(fs::absolute(path, error), error);
    if (error || !fs::is_regular_file(path))
        throw std::runtime_error("Arquivo importado nao encontrado: " + node->pacote);
    if (path.extension() != ".jls")
        throw std::runtime_error("Import de fonte exige um arquivo .jls: " + path.string());

    const std::string key = path.string();
    if (std::find(sourceStack.begin(), sourceStack.end(), path) != sourceStack.end())
        throw std::runtime_error("Import circular detectado em: " + key);
    if (importedSources.find(key) != importedSources.end())
        return Value::null();

    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error("Nao foi possivel ler o arquivo importado: " + key);
    const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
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

