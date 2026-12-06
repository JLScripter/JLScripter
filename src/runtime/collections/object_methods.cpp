#include "runtime/collections/collection_internal.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include "runtime/text/utf8.hpp"

namespace Collections
{
    namespace
    {
        std::vector<std::string> path(const Value &value)
        {
            const auto text = key(value);
            if (text.empty() || text.size() > 4096)
                fail("ObjectPathError", "Caminho deve ter entre 1 e 4096 bytes.", JLErrorCode::ARGUMENT);
            std::vector<std::string> result;
            std::size_t start = 0;
            for (;;)
            {
                const auto end = text.find('.', start);
                const auto part = text.substr(start, end == std::string::npos ? end : end - start);
                if (part.empty() || part.find_first_of("\r\n\t\0", 0, 4) != std::string::npos)
                    fail("ObjectPathError", "Caminho nao aceita segmentos vazios ou caracteres de controle.", JLErrorCode::ARGUMENT);
                result.push_back(part);
                if (result.size() > 128)
                    fail("ObjectPathError", "Caminho excede 128 segmentos.", JLErrorCode::ARGUMENT);
                if (end == std::string::npos)
                    return result;
                start = end + 1;
            }
        }
        void validateJson(const Value &value, std::set<const void *> &active, unsigned depth, bool useNativeSerialization)
        {
            if (depth > 128)
                fail("CollectionDepthError", "JSON excede 128 niveis.");
            if (value.tipo == ValueType::NUMBER && !std::isfinite(value.numero))
                fail("ObjectTypeError", "JSON exige numeros finitos.");
            if (value.tipo == ValueType::STRING && !jls::utf8::valid(value.texto))
                fail("ObjectTypeError", "JSON exige texto UTF-8 valido.");
            if (value.tipo == ValueType::FUNCTION || value.tipo == ValueType::MODULE || value.tipo == ValueType::VOID ||
                (value.tipo == ValueType::NATIVE_OBJECT && !useNativeSerialization))
                fail("ObjectTypeError", "Valor nao possui representacao JSON segura.");
            const void *pointer = value.tipo == ValueType::OBJECT ? static_cast<const void *>(value.objeto) : value.tipo == ValueType::LISTA ? static_cast<const void *>(value.lista)
                                                                                                                                             : nullptr;
            if (!pointer)
                return;
            if (!active.insert(pointer).second)
                fail("CollectionCycleError", "JSON nao representa ciclos.");
            if (value.tipo == ValueType::OBJECT)
                for (const auto &entry : value.objeto->itens())
                {
                    if (!jls::utf8::valid(entry.first))
                        fail("ObjectKeyError", "JSON exige chaves UTF-8 validas.");
                    validateJson(entry.second, active, depth + 1, useNativeSerialization);
                }
            else
                for (const auto &child : value.lista->valores)
                    validateJson(child, active, depth + 1, useNativeSerialization);
            active.erase(pointer);
        }
        void merge(Object &destination, Object &source, unsigned depth)
        {
            if (depth > 128)
                fail("CollectionDepthError", "Merge excede 128 niveis.");
            for (const auto &name : source.ordem())
            {
                const auto incoming = source.obter(name);
                if (incoming.tipo == ValueType::OBJECT && destination.existe(name) && destination.obter(name).tipo == ValueType::OBJECT)
                    merge(*destination.obter(name).objeto, *incoming.objeto, depth + 1);
                else
                    destination.definir(name, copy(incoming, true));
            }
        }
    }
    std::string json(const Value& value, bool useNativeSerialization)
    {
        std::set<const void*> active;
        validateJson(value, active, 0, useNativeSerialization);
        return value.toJson();
    }
    Value callObject(const Value &receiver, const Method &method, const std::vector<Value> &args, const Callback &callback)
    {
        auto &obj = object(receiver);
        using O = Operation;
        const auto op = method.operation;
        switch (op)
        {
        case O::OBJECT_size:
            return Value::fromNumber(obj.tamanho());
        case O::OBJECT_empty:
            return Value::fromBoolean(obj.tamanho() == 0);
        case O::OBJECT_has:
            return Value::fromBoolean(obj.existe(key(args[0])));
        case O::OBJECT_get:
        {
            auto name = key(args[0]);
            return obj.existe(name) ? obj.obter(name) : args.size() == 2 ? args[1]
                                                                         : obj.obter(name);
        }
        case O::OBJECT_set:
            assign(receiver, args[0], args[1]);
            return args[1];
        case O::OBJECT_remove:
        {
            std::vector<std::string> keys;
            for(const auto &value:args)keys.push_back(key(value));
            auto candidate=obj;
            bool present=false;
            for(const auto &name:keys) {
                present=present||candidate.existe(name);
                candidate.remover(name);
            }
            obj.substituir(candidate);
            return Value::fromBoolean(present);
        }
        case O::OBJECT_clear:
            obj.limpar();
            return Value::null();
        case O::OBJECT_keys:
        case O::OBJECT_values:
        case O::OBJECT_items:
        case O::OBJECT_entries:
        case O::OBJECT_toList:
        {
            std::vector<Value> result;
            for (const auto &name : obj.ordem())
            {
                const auto nameValue = Value::fromString(name);
                result.push_back(op == O::OBJECT_keys ? nameValue : op == O::OBJECT_values ? obj.obter(name)
                                                                                           : newList({nameValue, obj.obter(name)}));
            }
            return newList(result);
        }
        case O::OBJECT_copy:
        case O::OBJECT_clone:
            return copy(receiver, false);
        case O::OBJECT_deepClone:
            return copy(receiver, true);
        case O::OBJECT_merge:
        case O::OBJECT_update:
        case O::OBJECT_deepMerge:
        {
            auto &source = object(args[0]);
            if (op == O::OBJECT_deepMerge)
            {
                const auto incoming = copy(args[0], true);
                const auto candidate = copy(receiver, true);
                merge(*candidate.objeto, *incoming.objeto, 0);
                obj.substituir(*candidate.objeto);
            }
            else
            {
                // Validate all links before committing, including self-merge.
                const auto candidate = copy(receiver, false);
                for (const auto &name : source.ordem())
                {
                    const auto value = source.obter(name);
                    checkLink(receiver, value);
                    candidate.objeto->definir(name, value);
                }
                obj.substituir(*candidate.objeto);
            }
            return receiver;
        }
        case O::OBJECT_containsValue:
        case O::OBJECT_findKey:
            for (const auto &name : obj.ordem())
                if (equal(obj.obter(name), args[0]))
                    return op == O::OBJECT_containsValue ? Value::fromBoolean(true) : Value::fromString(name);
            return op == O::OBJECT_containsValue ? Value::fromBoolean(false) : Value::null();
        case O::OBJECT_pick:
        case O::OBJECT_omit:
        case O::OBJECT_hasAll:
        case O::OBJECT_hasAny:
        {
            std::set<std::string> wanted;
            for (const auto &value : list(args[0]).valores)
                wanted.insert(key(value));
            if (op == O::OBJECT_hasAll || op == O::OBJECT_hasAny)
            {
                for (const auto &name : wanted)
                {
                    if (op == O::OBJECT_hasAll && !obj.existe(name))
                        return Value::fromBoolean(false);
                    if (op == O::OBJECT_hasAny && obj.existe(name))
                        return Value::fromBoolean(true);
                }
                return Value::fromBoolean(op == O::OBJECT_hasAll);
            }
            auto result = std::make_shared<Object>();
            for (const auto &name : obj.ordem())
                if ((wanted.count(name) > 0) == (op == O::OBJECT_pick))
                    result->definir(name, obj.obter(name));
            return Value::fromOwnedObject(std::move(result));
        }
        case O::OBJECT_rename:
            obj.renomear(key(args[0]), key(args[1]));
            return receiver;
        case O::OBJECT_map:
        case O::OBJECT_mapValues:
        case O::OBJECT_mapKeys:
        case O::OBJECT_filter:
        {
            const auto snapshot = copy(receiver, false);
            auto result = std::make_shared<Object>();
            for (const auto &name : snapshot.objeto->ordem())
            {
                const auto value = snapshot.objeto->obter(name), nameValue = Value::fromString(name);
                const auto mapped = callback(args[0], op == O::OBJECT_mapKeys ? std::vector<Value>{nameValue, value} : std::vector<Value>{value, nameValue});
                if (op == O::OBJECT_filter)
                {
                    if (mapped.verdadeiro())
                        result->definir(name, value);
                }
                else if (op == O::OBJECT_mapKeys)
                    result->definir(key(mapped), value);
                else
                    result->definir(name, mapped);
            }
            return Value::fromOwnedObject(std::move(result));
        }
        case O::OBJECT_toJson:
        {
            return Value::fromString(json(receiver));
        }
        case O::OBJECT_equals:
            object(args[0]);
            return Value::fromBoolean(equal(receiver, args[0]));
        case O::OBJECT_freeze:
        case O::OBJECT_readOnly:
            obj.congelar();
            return receiver;
        case O::OBJECT_isFrozen:
            return Value::fromBoolean(obj.congelado());
        case O::OBJECT_getPath:
        case O::OBJECT_setPath:
        case O::OBJECT_removePath:
        {
            const auto parts = path(args[0]);
            Object *current = &obj;
            for (std::size_t i = 0; i + 1 < parts.size(); ++i)
            {
                if (!current->existe(parts[i]))
                {
                    if (op == O::OBJECT_removePath)
                        return Value::fromBoolean(false);
                    if (op == O::OBJECT_getPath)
                        fail("ObjectKeyError", "Caminho inexistente: " + args[0].texto, JLErrorCode::ARGUMENT);
                    // Build the missing branch privately. No partial changes on failure.
                    current->exigirMutavel();
                    checkLink(receiver, args[1]);
                    const auto branch = Value::fromOwnedObject(std::make_shared<Object>());
                    auto *leaf = branch.objeto;
                    for (std::size_t j = i + 1; j + 1 < parts.size(); ++j)
                    {
                        const auto child = Value::fromOwnedObject(std::make_shared<Object>());
                        leaf->definir(parts[j], child);
                        leaf = child.objeto;
                    }
                    leaf->definir(parts.back(), args[1]);
                    current->definir(parts[i], branch);
                    return args[1];
                }
                const auto child = current->obter(parts[i]);
                if (child.tipo != ValueType::OBJECT || !child.objeto)
                    fail("ObjectPathError", "O segmento '" + parts[i] + "' nao e objeto.", JLErrorCode::ARGUMENT);
                current = child.objeto;
            }
            if (op == O::OBJECT_getPath)
                return current->obter(parts.back());
            current->exigirMutavel();
            if (op == O::OBJECT_removePath)
            {
                bool present = current->existe(parts.back());
                current->remover(parts.back());
                return Value::fromBoolean(present);
            }
            checkLink(Value::fromObject(current), args[1]);
            current->definir(parts.back(), args[1]);
            return args[1];
        }
        default:
            fail("MethodError", "Operacao de objeto desconhecida.");
        }
    }
}
