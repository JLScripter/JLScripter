#include "runtime/collections/collection_methods.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>

// Deterministic allocation faults, confined to this standalone test process.
static long failAfter = -1;
void *operator new(std::size_t size) {
    if (failAfter == 0) { failAfter = -1; throw std::bad_alloc(); }
    if (failAfter > 0) --failAfter;
    if (auto *p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }

static void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
static Value number(int n) { return Value::fromNumber(n); }
static Value sequence(std::initializer_list<Value> values) {
    auto list = std::make_shared<List>(); list->valores = values;
    return Value::fromOwnedLista(list);
}
static void atomic(const std::string &method, const std::vector<Value> &args) {
    bool completed = false; unsigned failures = 0;
    for (long position = 0; position < 256 && !completed; ++position) {
        auto receiver = sequence({number(1), number(2), number(3)});
        auto alias = receiver;
        try {
            failAfter = position;
            Collections::call(receiver, method, args, {});
            failAfter = -1; completed = true;
        } catch (const std::bad_alloc &) {
            failAfter = -1; ++failures;
            check(Collections::json(receiver) == "[1,2,3]", "Allocation failure partially mutated a batch");
            check(alias.lista == receiver.lista, "Batch replaced receiver identity");
        } catch (...) { failAfter = -1; throw; }
    }
    check(completed && failures, "Allocation fault loop did not exercise the transaction");
}
int main() {
    try {
        auto original = sequence({number(1), number(2)});
        std::weak_ptr<List> lifetime;
        Value alias;
        {
            auto copy = Collections::call(original, "copiar", {}, {});
            check(bool(copy.listaRetida), "Collection result has no lifetime owner");
            lifetime = copy.listaRetida; alias = copy;
        }
        check(!lifetime.expired() && alias.lista->valores.size() == 2, "Collection alias lost its result");
        alias = Value::null();
        check(lifetime.expired(), "Collection result leaked after its last reference");
        auto source = Value::fromOwnedObject(std::make_shared<Object>());
        source.objeto->definir("a", number(1));
        {
            auto picked = Collections::call(source, "selecionar", {sequence({Value::fromString("a")})}, {});
            check(bool(picked.objetoRetido), "Object result has no lifetime owner");
        }
        atomic("adicionar", {number(4), number(5)});
        atomic("adicionarInicio", {number(4), number(5)});
        atomic("remover", {number(1), number(3)});
        atomic("removerEm", {number(0), number(2), number(0)});
        atomic("inserir", {number(1), number(4), number(5)});
        atomic("substituirEm", {number(1), number(1), number(4), number(5)});
        atomic("atualizarEm", {sequence({sequence({number(0),number(7)}),sequence({number(2),number(9)})})});
        atomic("removerTodos", {number(1)});
        std::cout << "COLLECTIONS_TRANSACTIONS_OK\n";
    } catch (const std::exception &e) { failAfter = -1; std::cerr << e.what() << '\n'; return 1; }
}
