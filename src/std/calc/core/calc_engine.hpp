#pragma once
#include "runtime/core/value.hpp"
class Module;
class CalcEngine final {
public:
    static constexpr const char *version = "2.0.0-dev";
    Value info() const;
    static void registerFunctions(Module &module);
};
