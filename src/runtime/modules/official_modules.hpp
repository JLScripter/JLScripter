#pragma once
#include "runtime/core/value.hpp"
#include <functional>
#include <vector>
class ModuleRegistry;
class Function;
class TimeRuntime;
using ModuleCallback = std::function<Value(const std::vector<Value>&)>;
using ModuleCallbackFactory = std::function<ModuleCallback(Function*)>;
using TimerCallbackFactory = std::function<std::function<void()>(Function*)>;
void registrarModulosOficiais(ModuleRegistry& registry, TimeRuntime& time,
    ModuleCallbackFactory callback, ModuleCallbackFactory isolatedCallback, TimerCallbackFactory timerCallback);
