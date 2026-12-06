#pragma once

#include <cstddef>
#include <limits>
#include <string>
#include "runtime/core/value.hpp"
#include <functional>

class Module;
class Value;
class Function;
class TimeRuntime;

class FsModule
{
public:
    using CallbackFactory=std::function<std::function<Value(const std::vector<Value>&)>(Function*)>;
    static Module *criar(CallbackFactory callback={},TimeRuntime* time=nullptr);
    // Shared binary backend for composing native modules without constructing
    // a second registry or converting binary files to text.
    static Value readBytes(const std::string &path,
                          std::size_t maxBytes = std::numeric_limits<std::size_t>::max());
};
