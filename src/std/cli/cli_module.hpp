#pragma once

#include <functional>
#include <string>
#include <vector>

class Function;
class Module;
class Value;

class CliModule
{
public:
    using Callback = std::function<Value(const std::vector<Value> &)>;
    using CallbackFactory = std::function<Callback(Function *)>;
    static Module *criar(CallbackFactory criarCallback);
    static void definirArgumentos(const std::vector<std::string> &argumentos);
    static std::vector<std::string> argumentos();
};
