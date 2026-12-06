#pragma once
#include "runtime/core/value.hpp"
#include <functional>
#include <string>
#include <vector>

namespace Collections
{
    // A single contract table drives dispatch, aliases and editor/REPL metadata.
    enum class Operation
    {
#define JLS_METHOD(type, id, pt, en, min, max, mutates, returns, parameters, doc) type##_##id,
#include "runtime/collections/collection_methods.def"
#include "runtime/text/string_methods.def"
#undef JLS_METHOD
    };
    struct Method
    {
        ValueType type;
        Operation operation;
        const char *name;
        const char *alias;
        std::size_t minArgs, maxArgs;
        bool mutates;
        const char *returns;
        const char *parameters;
        const char *documentation;
    };
    using Callback = std::function<Value(const Value &, const std::vector<Value> &)>;
    const std::vector<Method> &methods();
    const Method* find(ValueType type, const std::string& name);
    std::vector<std::string> names(ValueType type);
    bool has(ValueType type, const std::string &name);
    Value call(const Value &receiver, const std::string &name, const std::vector<Value> &args, const Callback &callback);
    // Zero-based positions shared by list/string methods and bracket access.
    // The exclusive end (and insertion position) may equal the sequence size.
    std::size_t index(const Value &value, std::size_t size, bool end = false, const char* category = "ListIndexError");
    void assign(const Value &receiver, const Value &key, const Value &value);
    Value at(const Value &receiver, const Value &key);
    bool equal(const Value &a, const Value &b);
    std::string json(const Value& value, bool useNativeSerialization = false);
    void checkLink(const Value &receiver, const Value &incoming);
}
