#pragma once

#include <functional>
#include <vector>

class Function;
class Module;
class Value;

struct TestSummary { int aprovados = 0; int falhos = 0; };

class TestModule
{
public:
    using Callback = std::function<Value(const std::vector<Value> &)>;
    using CallbackFactory = std::function<Callback(Function *)>;
    static Module *criar(CallbackFactory criarCallback);
    static void reiniciar();
    static TestSummary resumo();
};
