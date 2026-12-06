#include "runtime/collections/collection_internal.hpp"
#include "runtime/text/string_methods.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <unordered_set>

namespace Collections
{
    [[noreturn]] void fail(const std::string &category, const std::string &message, JLErrorCode code)
    {
        throw JLRuntimeError(code, category + ": " + message, "collections");
    }
    const std::vector<Method> &methods()
    {
        static const std::vector<Method> table = {
#define JLS_METHOD(type, id, pt, en, min, max, mutates, returns, parameters, doc) \
    {ValueType::type, Operation::type##_##id, pt, en, min, max, mutates, returns, parameters, doc},
#include "runtime/collections/collection_methods.def"
#include "runtime/text/string_methods.def"
#undef JLS_METHOD
        };
        return table;
    }
    std::vector<std::string> names(ValueType type)
    {
        std::vector<std::string> result;
        for (const auto &method : methods())
            if (method.type == type)
            {
                result.emplace_back(method.name);
                result.emplace_back(method.alias);
            }
        #define JLS_COLLECTION_ALIAS(receiver, alias, original) if(type==ValueType::receiver)result.emplace_back(alias);
        #include "runtime/collections/collection_aliases.def"
        #undef JLS_COLLECTION_ALIAS
        return result;
    }
    const Method* find(ValueType type, const std::string &name)
    {
        std::string canonical=name;
        #define JLS_COLLECTION_ALIAS(receiver, alias, original) if(type==ValueType::receiver && name==alias)canonical=original;
        #include "runtime/collections/collection_aliases.def"
        #undef JLS_COLLECTION_ALIAS
        for (const auto &method : methods())
            if (method.type == type && (canonical == method.name || canonical == method.alias))
                return &method;
        return nullptr;
    }
    bool has(ValueType type, const std::string &name) { return find(type,name)!=nullptr; }
    Value call(const Value &receiver, const std::string &name, const std::vector<Value> &args, const Callback &callback)
    {
        try
        {
            const auto *selected=find(receiver.tipo,name);
            for (const auto &method : methods())
            {
                if (&method != selected)
                    continue;
                if (args.size() < method.minArgs || args.size() > method.maxArgs)
                    fail("ArgumentError", name + "() espera " + std::to_string(method.minArgs) + " a " + std::to_string(method.maxArgs) + " argumentos; recebeu " + std::to_string(args.size()) + ".", JLErrorCode::ARGUMENT);
                if (std::string(method.parameters).rfind("func", 0) == 0 &&
                    (args[0].tipo != ValueType::FUNCTION || !args[0].funcao))
                    fail("CallbackError", "Era esperada uma funcao JLScript.");
                if (receiver.tipo == ValueType::OBJECT && method.mutates &&
                    method.operation != Operation::OBJECT_freeze && method.operation != Operation::OBJECT_readOnly)
                    object(receiver).exigirMutavel();
                if (receiver.tipo == ValueType::STRING) return NativeText::call(receiver, method, args);
                return receiver.tipo == ValueType::LISTA ? callList(receiver, method, args, callback) : callObject(receiver, method, args, callback);
            }
            fail("MethodError", "Metodo inexistente: " + name, JLErrorCode::FUNCTION_NOT_FOUND);
        }
        catch (JLRuntimeError &error)
        {
            // Preserve a nested callback's own context; enrich only collection helpers.
            if (error.function == "collections" || error.function == "string" || error.function == "object")
                error.function = std::string(receiver.tipo == ValueType::LISTA ? "list." :
                                             receiver.tipo == ValueType::STRING ? "string." : "object.") + name;
            throw;
        }
    }
    List &list(const Value &value)
    {
        if (value.tipo != ValueType::LISTA || !value.lista)
            fail("ListTypeError", "Era esperada uma lista.");
        return *value.lista;
    }
    Object &object(const Value &value)
    {
        if (value.tipo != ValueType::OBJECT || !value.objeto)
            fail("ObjectTypeError", "Era esperado um objeto.");
        return *value.objeto;
    }
    std::string key(const Value &value)
    {
        if (value.tipo != ValueType::STRING)
            fail("ObjectKeyError", "A chave deve ser texto.");
        return value.texto;
    }
    Value newList(const std::vector<Value> &values)
    {
        auto result = std::make_shared<List>();
        result->valores = values;
        return Value::fromOwnedLista(std::move(result));
    }
    std::size_t integer(const Value &value, const std::string &label, const char* category)
    {
        if (value.tipo != ValueType::NUMBER || !std::isfinite(value.numero) ||
            value.numero < 0 || std::floor(value.numero) != value.numero || value.numero > 2147483647.0)
            fail(category, label + " deve ser inteiro nao negativo ate 2147483647.", JLErrorCode::ARGUMENT);
        return static_cast<std::size_t>(value.numero);
    }
    std::size_t index(const Value &value, std::size_t size, bool end, const char* category)
    {
        const auto position = integer(value, "Indice", category);
        if (position > size || (!end && position == size))
            fail(category, "Indice " + value.toString() + " fora do intervalo. Tamanho da sequencia: " + std::to_string(size) + ". Indices comecam em 0; o limite final exclusivo e o tamanho.", JLErrorCode::ARGUMENT);
        return position;
    }
    int compare(const Value &a, const Value &b)
    {
        if (a.tipo != b.tipo || (a.tipo != ValueType::NUMBER && a.tipo != ValueType::STRING))
            fail("ListTypeError", "Ordenacao exige numeros finitos ou textos do mesmo tipo.");
        if (a.tipo == ValueType::NUMBER)
        {
            if (!std::isfinite(a.numero) || !std::isfinite(b.numero))
                fail("ListTypeError", "Ordenacao exige numeros finitos.");
            return a.numero < b.numero ? -1 : a.numero > b.numero ? 1
                                                                  : 0;
        }
        return a.texto < b.texto ? -1 : a.texto > b.texto ? 1
                                                          : 0;
    }
    namespace
    {
        using Pair = std::pair<const void *, const void *>;
        bool equivalent(const Value &a, const Value &b, std::set<Pair> &seen, unsigned depth)
        {
            if (depth > 128)
                fail("CollectionDepthError", "Comparacao excede 128 niveis.");
            if (a.tipo != b.tipo)
                return false;
            if (a.tipo == ValueType::LISTA)
            {
                if (a.lista == b.lista)
                    return true;
                if (!a.lista || !b.lista || a.lista->valores.size() != b.lista->valores.size())
                    return false;
                if (!seen.emplace(a.lista, b.lista).second)
                    return true;
                for (std::size_t i = 0; i < a.lista->valores.size(); ++i)
                    if (!equivalent(a.lista->valores[i], b.lista->valores[i], seen, depth + 1))
                        return false;
                return true;
            }
            if (a.tipo == ValueType::OBJECT)
            {
                if (a.objeto == b.objeto)
                    return true;
                if (!a.objeto || !b.objeto || a.objeto->tamanho() != b.objeto->tamanho())
                    return false;
                if (!seen.emplace(a.objeto, b.objeto).second)
                    return true;
                for (const auto &entry : a.objeto->itens())
                    if (!b.objeto->existe(entry.first) || !equivalent(entry.second, b.objeto->obter(entry.first), seen, depth + 1))
                        return false;
                return true;
            }
            return a == b;
        }
        Value clone(const Value &value, bool deep, std::unordered_set<const void *> &active, unsigned depth)
        {
            if (depth > 128)
                fail("CollectionDepthError", "Clone excede 128 niveis.");
            const void *pointer = value.tipo == ValueType::LISTA ? static_cast<const void *>(value.lista) : value.tipo == ValueType::OBJECT ? static_cast<const void *>(value.objeto)
                                                                                                                                            : nullptr;
            if (!pointer)
                return value;
            if (!active.insert(pointer).second)
                fail("CollectionCycleError", "Clone profundo nao aceita ciclos.");
            Value result;
            if (value.tipo == ValueType::LISTA)
            {
                result = newList();
                for (const auto &child : value.lista->valores)
                    result.lista->adicionar(deep ? clone(child, true, active, depth + 1) : child);
            }
            else
            {
                result = Value::fromOwnedObject(std::make_shared<Object>());
                for (const auto &name : value.objeto->ordem())
                {
                    const auto child = value.objeto->obter(name);
                    result.objeto->definir(name, deep ? clone(child, true, active, depth + 1) : child);
                }
            }
            active.erase(pointer);
            return result;
        }
        void link(const Value &value, const void *target, std::unordered_set<const void *> &seen, unsigned depth)
        {
            if (depth > 128)
                fail("CollectionDepthError", "Estrutura excede 128 niveis.");
            const void *pointer = value.tipo == ValueType::LISTA ? static_cast<const void *>(value.lista) : value.tipo == ValueType::OBJECT ? static_cast<const void *>(value.objeto)
                                                                                                                                            : nullptr;
            if (!pointer)
                return;
            if (pointer == target)
                fail("CollectionCycleError", "A atribuicao criaria uma referencia ciclica.");
            if (!seen.insert(pointer).second)
                return;
            if (value.tipo == ValueType::LISTA)
                for (const auto &child : value.lista->valores)
                    link(child, target, seen, depth + 1);
            else
                for (const auto &child : value.objeto->itens())
                    link(child.second, target, seen, depth + 1);
        }
    }
    bool equal(const Value &a, const Value &b)
    {
        std::set<Pair> seen;
        return equivalent(a, b, seen, 0);
    }
    Value copy(const Value &value, bool deep)
    {
        std::unordered_set<const void *> active;
        return clone(value, deep, active, 0);
    }
    void checkLink(const Value &receiver, const Value &incoming)
    {
        const void *pointer = receiver.tipo == ValueType::LISTA ? static_cast<const void *>(receiver.lista) : static_cast<const void *>(receiver.objeto);
        std::unordered_set<const void *> seen;
        link(incoming, pointer, seen, 0);
    }
    Value at(const Value &receiver, const Value &position)
    {
        if (receiver.tipo == ValueType::STRING) return NativeText::character(receiver, position);
        if (receiver.tipo == ValueType::LISTA)
        {
            auto &values = list(receiver).valores;
            return values[index(position, values.size())];
        }
        if (receiver.tipo == ValueType::OBJECT)
            return object(receiver).obter(key(position));
        fail("IndexTypeError", "Somente listas e objetos aceitam indexacao.");
    }
    void assign(const Value &receiver, const Value &position, const Value &value)
    {
        if (receiver.tipo == ValueType::STRING) fail("StringValueError", "Texto e imutavel; atribua uma nova String.");
        if (receiver.tipo == ValueType::LISTA)
        {
            auto &values = list(receiver).valores;
            auto i = index(position, values.size());
            checkLink(receiver, value);
            values[i] = value;
            return;
        }
        if (receiver.tipo == ValueType::OBJECT)
        {
            auto name = key(position);
            object(receiver).exigirMutavel();
            checkLink(receiver, value);
            object(receiver).definir(name, value);
            return;
        }
        fail("IndexTypeError", "Atribuicao indexada exige lista ou objeto.");
    }
}
