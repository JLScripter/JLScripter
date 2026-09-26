#pragma once

#include <functional>
#include <vector>

class Function;
class Module;
class Value;

class ThreadModule
{
public:
    using IsolatedCallback = std::function<Value(const std::vector<Value> &)>;
    using CallbackFactory = std::function<IsolatedCallback(Function *)>;
    static Module *criar(CallbackFactory criarCallback);
};
