#pragma once
#include "runtime/collections/collection_methods.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "diagnostics/runtime_error.hpp"

namespace Collections
{
    [[noreturn]] void fail(const std::string &category, const std::string &message, JLErrorCode code = JLErrorCode::TYPE);
    std::string key(const Value &value);
    List &list(const Value &value);
    Object &object(const Value &value);
    Value newList(const std::vector<Value> &values = {});
    Value copy(const Value &value, bool deep);
    int compare(const Value &a, const Value &b);
    std::size_t integer(const Value &value, const std::string &label, const char *category = "ListIndexError");
    Value callList(const Value &receiver, const Method &method, const std::vector<Value> &args, const Callback &callback);
    Value callObject(const Value &receiver, const Method &method, const std::vector<Value> &args, const Callback &callback);
}
