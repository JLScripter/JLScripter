#include "runtime/interpreter/interpreter.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "frontend/lexer/keywords.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/collections/collection_methods.hpp"
#include "tooling/language/native_metadata.hpp"
#include <algorithm>
#include <set>
#include <sstream>

std::vector<SessionBinding> Interpreter::sessionBindings()
{
    std::vector<SessionBinding> result;
    auto names = global.nomesLocais();
    std::sort(names.begin(), names.end());
    for (const auto &name : names)
    {
        const auto value = global.obter(name);
        const char *type = "unknown";
        switch (value.tipo)
        {
        case ValueType::NULL_VALUE:
            type = "null";
            break;
        case ValueType::NUMBER:
            type = "number";
            break;
        case ValueType::DURATION:
            type = "duration";
            break;
        case ValueType::STYLE_LENGTH:
            type = "style-length";
            break;
        case ValueType::COLOR:
            type = "color";
            break;
        case ValueType::STRING:
            type = "string";
            break;
        case ValueType::BOOLEAN:
            type = "boolean";
            break;
        case ValueType::VOID:
            type = "void";
            break;
        case ValueType::LISTA:
            type = "list";
            break;
        case ValueType::OBJECT:
            type = "object";
            break;
        case ValueType::FUNCTION:
            type = "function";
            break;
        case ValueType::MODULE:
            type = "module";
            break;
        case ValueType::NATIVE_OBJECT:
            type = "native";
            break;
        case ValueType::BYTES:
            type = "bytes";
            break;
        }
        result.push_back({name, type, value.tipo == ValueType::MODULE});
    }
    return result;
}

Value Interpreter::sessionValue(const std::string &name) { return global.obter(name); }

std::vector<std::string> Interpreter::candidatosCompletamento(const std::string &receiver)
{
    std::set<std::string> names;
    if (receiver.empty())
    {
        for (const auto &keyword : Keywords::contextuais)
            names.insert(keyword.first);
        for (const auto &keyword : Keywords::tabela)
            names.insert(keyword.first);
        for (const auto &name : Builtin::nomes())
            names.insert(name);
        for (const auto &name : global.nomesLocais())
            names.insert(name);
        for (const auto &name : moduleRegistry.nomes())
            if(!moduleRegistry.aliasDeprecated(name))names.insert("#" + name);
    }
    else
    {
        std::istringstream input(receiver);
        std::string part;
        if (!std::getline(input, part, '.') || !global.existe(part))
            return {};
        Value value = global.obter(part);
        while (std::getline(input, part, '.'))
        {
            if (value.tipo == ValueType::MODULE && value.modulo && value.modulo->existe(part))
                value = value.modulo->obter(part);
            else if (value.tipo == ValueType::OBJECT && value.objeto && value.objeto->existe(part))
                value = value.objeto->obter(part);
            else
                return {};
        }
        std::vector<std::string> members;
        if (value.tipo == ValueType::MODULE && value.modulo)
            members = value.modulo->nomesPublicos();
        else if (value.tipo == ValueType::OBJECT && value.objeto)
            members = value.objeto->ordem();
        else if (value.tipo == ValueType::NATIVE_OBJECT && value.nativo)
            members = jls::metadata::nativeMembers(*value.nativo);
        else if (value.tipo == ValueType::BYTES && value.bytes)
            members = jls::metadata::nativeMembers(*value.bytes);
        if (value.tipo == ValueType::LISTA || value.tipo == ValueType::OBJECT || value.tipo == ValueType::STRING)
        {
            auto methods = Collections::names(value.tipo);
            members.insert(members.end(), methods.begin(), methods.end());
        }
        for (const auto &name : members)
            names.insert(receiver + "." + name);
    }
    return {names.begin(), names.end()};
}
