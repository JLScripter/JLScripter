#pragma once

#include "runtime/time/time_runtime.hpp"

#include <functional>

class Function;
class Module;

class TimeModule
{
public:
    using CallbackFactory = std::function<TimeRuntime::Callback(Function*)>;
    static Module* criar(TimeRuntime& runtime, CallbackFactory criarCallback);
};
