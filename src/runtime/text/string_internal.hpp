#pragma once
#include "runtime/text/string_methods.hpp"
#include "runtime/collections/collection_methods.hpp"
#include "runtime/core/list.hpp"
#include "diagnostics/runtime_error.hpp"
#include <functional>
#include <string_view>

namespace NativeText
{
    [[noreturn]] void error(const std::string &category, const std::string &message, JLErrorCode code = JLErrorCode::TYPE);
    void validate(std::string_view text);
    const std::string &text(const Value &value);
    std::u32string decode(std::string_view text);
    std::string encode(const std::u32string &text);
    void append(std::string &output, std::string_view part);
    void append(std::string &output, char32_t scalar);
    std::size_t natural(const Value &value, const std::string &label);
    enum class Case
    {
        Upper,
        Lower,
        Title,
        Fold
    };
    enum class Property
    {
        Alpha,
        Alnum,
        Space,
        Upper,
        Lower,
        Cased,
        Ignorable
    };
    bool property(char32_t cp, Property which);
    std::string changeCase(const std::u32string &input, Case mode, bool capitalize = false, bool title = false);
    Value list(std::vector<Value> values);
    void push(std::vector<Value> &output, Value value);
    // Linear-time KMP shared by search, non-overlapping replace and split.
    void matches(std::string_view input, std::string_view needle, bool overlap,
                 const std::function<bool(std::size_t)> &visitor);
    Value advanced(const Value &receiver, const Collections::Method &method, const std::vector<Value> &args);
}
