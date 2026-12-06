#include "runtime/modules/library_manifest.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/ast/ast.hpp"
#include "frontend/lexer/keywords.hpp"
#include "diagnostics/runtime_error.hpp"
#include "tooling/package/package_metadata.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <set>
#include <unordered_set>

namespace jls::libraries {
namespace fs = std::filesystem;
namespace {
[[noreturn]] void fail(const fs::path &path, const std::string &message) {
    throw JLRuntimeError(JLErrorCode::INVALID_IMPORT, "JLBManifestError: " + path.u8string() + ": " + message, "jlb");
}

class Reader {
    const fs::path path;
    const std::vector<Token> tokens;
    std::size_t index = 0;
    bool accept(TokenType type) { if (tokens[index].tipo != type) return false; ++index; return true; }
    Token take(TokenType type, const char *message) { if (tokens[index].tipo != type) fail(path, message); return tokens[index++]; }
public:
    Reader(const fs::path &file, const std::string &text) : path(file), tokens(Lexer(text).analisar()) {}
    std::vector<Binding> imports;
    std::vector<std::string> sources;
    std::vector<std::string> manifests;
    void parse() {
        if (take(TokenType::IDENTIFICADOR, "esperado imports { ... }").lexema != "imports") fail(path, "esperado imports { ... }");
        take(TokenType::CHAVE_ABRE, "esperado '{' após imports");
        std::unordered_set<std::string> aliases;
        while (tokens[index].tipo != TokenType::CHAVE_FECHA) {
            if (tokens[index].tipo == TokenType::STRING) {
                manifests.push_back(take(TokenType::STRING, "esperado manifesto").lexema);
                if (manifests.size() > 128) fail(path, "limite de manifestos excedido");
                if (!accept(TokenType::VIRGULA)) accept(TokenType::PONTO_VIRGULA);
                continue;
            }
            take(TokenType::HASH, "esperado #biblioteca");
            const auto module = take(TokenType::IDENTIFICADOR, "nome de biblioteca inválido").lexema;
            const auto alias = accept(TokenType::DOIS_PONTOS) ? take(TokenType::STRING, "alias deve ser texto").lexema : module;
            if (alias.empty() || !(std::isalpha(static_cast<unsigned char>(alias[0])) || alias[0] == '_') ||
                !std::all_of(alias.begin() + 1, alias.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; }) ||
                Keywords::existe(alias)) fail(path, "alias inválido: " + alias);
            if (!aliases.insert(alias).second) fail(path, "alias duplicado: " + alias);
            imports.push_back({module, alias, path});
            if (imports.size() > 128) fail(path, "limite de 128 imports excedido");
            if (!accept(TokenType::VIRGULA)) accept(TokenType::PONTO_VIRGULA);
        }
        take(TokenType::CHAVE_FECHA, "esperado '}'");
        if (tokens[index].tipo == TokenType::FIM) return;
        if (take(TokenType::IDENTIFICADOR, "esperado JLScript(src=...)").lexema != "JLScript") fail(path, "esperado JLScript(src=...)");
        take(TokenType::PARENTESE_ABRE, "esperado '('");
        if (take(TokenType::IDENTIFICADOR, "esperado src").lexema != "src") fail(path, "esperado src");
        take(TokenType::ATRIBUICAO, "esperado '=' após src");
        const bool list = accept(TokenType::COLCHETE_ABRE);
        do {
            sources.push_back(take(TokenType::STRING, "src exige caminho textual .jls").lexema);
            if (sources.size() > 256) fail(path, "limite de 256 arquivos excedido");
        } while (list && accept(TokenType::VIRGULA));
        if (list) take(TokenType::COLCHETE_FECHA, "esperado ']'");
        take(TokenType::PARENTESE_FECHA, "esperado ')'");
        accept(TokenType::PONTO_VIRGULA);
        take(TokenType::FIM, "código adicional não é permitido no manifesto");
    }
};
}

namespace {
Reader readManifest(const fs::path &path) {
    auto text = jls::packages::readText(path, 1024 * 1024);
    if (text.compare(0,4,"JLSB") == 0) fail(path,"bytecode nao e manifesto textual");
    Reader reader(path,text); reader.parse(); return reader;
}
fs::path resolve(const fs::path &path, const std::string &entry, const char *ext) {
    auto relative = fs::u8path(entry);
    if (relative.is_absolute() || relative.has_root_name()) fail(path,"caminho deve ser relativo");
    auto target = fs::weakly_canonical(path.parent_path()/relative);
    if (target.extension()!=ext || !fs::is_regular_file(target)) fail(path,"arquivo invalido: "+entry);
    return target;
}
void collect(const fs::path &path, std::vector<Binding> &out, std::set<fs::path> &active, std::set<fs::path> &done) {
    if (active.count(path)) fail(path,"import circular JLB");
    if (done.count(path)) return;
    if (active.size()+done.size()>=128) fail(path,"limite de manifestos excedido");
    active.insert(path);
    auto reader=readManifest(path);
    for (const auto &entry:reader.manifests) collect(resolve(path,entry,".jlb"),out,active,done);
    for (const auto &binding:reader.imports) {
        if (!jls::packages::isOfficialModule(binding.module)) fail(path,"biblioteca oficial inexistente: #"+binding.module);
        auto found=std::find_if(out.begin(),out.end(),[&](const Binding &b){return b.alias==binding.alias;});
        if(found!=out.end()) { if(found->module!=binding.module) fail(path,"alias em conflito: "+binding.alias); }
        else out.push_back(binding);
    }
    active.erase(path); done.insert(path);
}
}
std::vector<Binding> explicitBindings(const fs::path &path) {
    std::vector<Binding> result; std::set<fs::path> active,done;
    collect(fs::weakly_canonical(path),result,active,done); return result;
}
fs::path entryFor(const fs::path &path) {
    auto reader=readManifest(path);
    if(reader.sources.size()!=1) fail(path,"execucao exige exatamente um src; use jls run arquivo.jls para multiplos vinculos");
    explicitBindings(path);
    auto target=resolve(path,reader.sources.front(),".jls");
    auto root=fs::weakly_canonical(jls::packages::projectRoot(target));
    auto dir=target.parent_path();
    auto owner=fs::weakly_canonical(path).parent_path();
    while(dir!=owner && dir!=root && dir!=dir.root_path()) dir=dir.parent_path();
    if(dir!=owner) fail(path,"src deve estar no escopo de descoberta do manifesto; use jls.json na raiz para subpastas");
    return target;
}
std::vector<Binding> bindingsFor(const fs::path &source, const std::vector<ASTNode *> &tree) {
    std::vector<fs::path> manifests;
    const auto root = fs::weakly_canonical(jls::packages::projectRoot(source));
    auto directory = source.parent_path();
    for (;;) {
        for (const auto &entry : fs::directory_iterator(directory)) {
            if (entry.path().extension() == ".jlb" && entry.is_regular_file()) {
                manifests.push_back(entry.path());
                if (manifests.size() > 128) fail(source, "limite de 128 manifestos excedido");
            }
        }
        if (directory == root || directory == directory.root_path()) break;
        directory = directory.parent_path();
    }
    std::sort(manifests.begin(), manifests.end());
    std::vector<Binding> result;
    std::unordered_set<std::string> used;
    for (const auto &path : manifests) {
        std::ifstream input(path, std::ios::binary);
        if (!input) fail(path, "não foi possível ler o arquivo");
        char magic[4]{}; input.read(magic, 4);
        if (input.gcount() == 4 && std::string(magic, 4) == "JLSB") continue;
        input.clear(); input.seekg(0, std::ios::end);
        const auto size = input.tellg();
        if (size < 0 || size > 1024 * 1024) fail(path, "manifesto excede 1 MiB");
        input.seekg(0);
        const std::string text((std::istreambuf_iterator<char>(input)), {});
        Reader reader(path, text); reader.parse();
        bool linked = false;
        std::set<fs::path> paths;
        for (const auto &entry : reader.sources) {
            std::error_code ec;
            const fs::path target = fs::weakly_canonical(path.parent_path() / fs::u8path(entry), ec);
            if (ec || target.extension() != ".jls" || !fs::is_regular_file(target)) fail(path, "arquivo .jls vinculado não encontrado: " + entry);
            if (!paths.insert(target).second) fail(path, "arquivo vinculado duplicado: " + entry);
            if (target == source) linked = true;
        }
        if (!linked) continue;
        for (const auto &binding : explicitBindings(path)) {
            if (!used.insert(binding.alias).second) {
                auto existing=std::find_if(result.begin(),result.end(),[&](const Binding &b){return b.alias==binding.alias;});
                if(existing->module!=binding.module) fail(path,"alias em conflito entre manifestos: "+binding.alias);
                continue;
            }
            result.push_back(binding);
        }
    }
    if (result.empty()) return result;
    const auto conflict = [](const std::string &name) {
        throw JLRuntimeError(JLErrorCode::INVALID_IMPORT,
            "JLBConflictError: alias '" + name + "' conflita com uma declaracao do arquivo.", "jlb");
    };
    const auto checkImport = [&](const ImportNode *node) {
        const auto name = node->apelido.empty()
            ? node->pacote.substr(!node->pacote.empty() && node->pacote.front() == '#' ? 1 : 0) : node->apelido;
        if (!used.count(name)) return;
        for (const auto &binding : result)
            if (binding.alias == name && node->pacote != "#" + binding.module) conflict(name);
    };
    for (const auto *node : tree) {
        switch (node->tipo) {
        case NodeType::VARIABLE: {
            const auto &name = static_cast<const VariableNode *>(node)->nome;
            if (used.count(name)) conflict(name);
            break;
        }
        case NodeType::FUNCTION: {
            const auto &name = static_cast<const FunctionNode *>(node)->nome;
            if (used.count(name)) conflict(name);
            break;
        }
        case NodeType::EXTRACT:
            for (const auto &name : static_cast<const ExtractNode *>(node)->names)
                if (used.count(name)) conflict(name);
            break;
        case NodeType::IMPORT: checkImport(static_cast<const ImportNode *>(node)); break;
        case NodeType::IMPORT_LIST:
            for (const auto *item : static_cast<const ImportListNode *>(node)->imports) checkImport(item);
            break;
        default: break;
        }
    }
    return result;
}
}
