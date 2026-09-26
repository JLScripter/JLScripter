#pragma once

#include <functional>
#include <vector>

class Function;
class Module;
class Value;

class NetModule
{
public:
    using Callback = std::function<Value(const std::vector<Value> &)>;
    using CallbackFactory = std::function<Callback(Function *)>;
    static Module *criar(CallbackFactory criarCallback);
};
