#include "runtime/core/scope.hpp"
#include "frontend/ast/ast.hpp"
#include <stdexcept>
#include <mutex>
#include <vector>
#include <algorithm>

struct Scope::CaptureRegistry
{
    std::mutex mutex;
    std::vector<std::weak_ptr<Scope>> scopes;
    std::size_t registrations = 0;
};

Scope::Scope(
    Scope* pai
)
{
    this->pai = pai;
    capturas = pai ? pai->capturas : std::make_shared<CaptureRegistry>();
}

Scope::Scope(Scope *parent, const std::vector<std::pair<std::string, Value>> &fileAliases)
    : Scope(parent)
{
    for (const auto &alias : fileAliases)
        definir(alias.first, alias.second);
    fileOverlay = true;
}

bool Scope::hasFileOverlay() const
{
    for (auto scope = this; scope; scope = scope->pai)
        if (scope->fileOverlay) return true;
    return false;
}

bool Scope::containsModule(const Module *module)
{
    for (auto scope=this; scope; scope=scope->pai) {
        for (const auto &[name,cell] : scope->variaveis)
            if (cell->tipo==ValueType::MODULE && cell->modulo==module && findValue(name)==cell.get()) return true;
    }
    return false;
}

Scope &Scope::declarationScope()
{
    auto scope = this;
    while (scope->fileOverlay) scope = scope->pai;
    return *scope;
}

Value *Scope::findValue(const std::string &name)
{
    bool crossedFile = false;
    for (auto scope = this; scope; scope = scope->pai) {
        if (scope->fileOverlay && crossedFile) continue;
        crossedFile = crossedFile || scope->fileOverlay;
        const auto it = scope->variaveis.find(name);
        if (it != scope->variaveis.end()) return it->second.get();
    }
    return nullptr;
}

void Scope::definir(
    const std::string& nome,
    const Value& valor
)
{
    auto &target = fileOverlay && variaveis.count(nome) ? *this : declarationScope();
    target.variaveis[nome] = std::make_shared<Value>(valor);
}

std::vector<std::string> Scope::nomesLocais() const
{
    std::vector<std::string> names;
    for(const auto& item : variaveis) names.push_back(item.first);
    return names;
}

void Scope::definirLote(const std::vector<std::pair<std::string, Value>> &bindings)
{
    auto &dest = declarationScope().variaveis;
    auto updated = dest;
    for (const auto &binding : bindings)
        updated[binding.first] = std::make_shared<Value>(binding.second);
    dest.swap(updated);
}

bool Scope::existe(
    const std::string& nome
)
{

    return findValue(nome) != nullptr;
}

Value Scope::obter(const std::string &nome)
{
    if (const auto value = findValue(nome)) return *value;
    throw std::runtime_error("Variavel nao encontrada: " + nome);
}

void Scope::atribuir(const std::string &nome, const Value &valor)
{
    if (auto binding = findValue(nome)) {
        *binding = valor;
        return;
    }
    throw std::runtime_error("Variavel nao encontrada: " + nome);
}
void Scope::definirFuncao(
    const std::string& nome,
    FunctionNode* funcao
)
{
    declarationScope().funcoes[nome] = funcao;
}
bool Scope::existeFuncao(
    const std::string& nome
)
{
    if(funcoes.count(nome))
        return true;

    if(pai)
        return pai->existeFuncao(nome);

    return false;
}
FunctionNode* Scope::obterFuncao(
    const std::string& nome
)
{
    auto it = funcoes.find(nome);

    if(it != funcoes.end())
        return it->second;

    if(pai)
        return pai->obterFuncao(nome);

    throw std::runtime_error(
        "Funcao nao encontrada: " + nome
    );
}

std::shared_ptr<Scope> Scope::capturar(Scope* escopo, Scope* raizEstavel)
{
    if (!escopo || escopo == raizEstavel) return {};
    auto copia = std::make_shared<Scope>();
    copia->capturas = escopo->capturas;
    // O mapa é copiado, mas cada binding é compartilhado. Assim closures
    // preservam o ambiente léxico completo e observam atribuições posteriores
    // sem depender da vida do Scope original na pilha.
    copia->fileOverlay = escopo->fileOverlay;
    copia->variaveis = escopo->variaveis;
    copia->funcoes = escopo->funcoes;
    if (escopo->pai == raizEstavel)
    {
        copia->pai = raizEstavel;
    }
    else if (escopo->pai)
    {
        copia->paiRetido = capturar(escopo->pai, raizEstavel);
        copia->pai = copia->paiRetido.get();
    }
    {
        std::lock_guard<std::mutex> lock(copia->capturas->mutex);
        auto& registry = *copia->capturas;
        // Bound expired metadata in long sessions without scanning every call.
        if (++registry.registrations % 256 == 0)
            registry.scopes.erase(std::remove_if(registry.scopes.begin(), registry.scopes.end(),
                [](const auto& entry) { return entry.expired(); }), registry.scopes.end());
        registry.scopes.emplace_back(copia);
    }
    return copia;
}

std::size_t Scope::capturasVivas() const
{
    std::lock_guard<std::mutex> lock(capturas->mutex);
    return static_cast<std::size_t>(std::count_if(capturas->scopes.begin(), capturas->scopes.end(),
        [](const auto& entry) { return !entry.expired(); }));
}

void Scope::encerrar()
{
    if (pai) throw std::logic_error("Somente o escopo raiz pode encerrar o runtime.");
    // Native handles (notably ThreadTask) are destroyed/joined while AST and
    // captured scopes still exist. Never hold the registry mutex during join.
    variaveis.clear();
    funcoes.clear();
    std::vector<std::weak_ptr<Scope>> retained;
    {
        std::lock_guard<std::mutex> lock(capturas->mutex);
        retained.swap(capturas->scopes);
    }
    for (const auto& weak : retained)
    {
        if (auto scope = weak.lock())
        {
            scope->variaveis.clear();
            scope->funcoes.clear();
        }
    }
}
