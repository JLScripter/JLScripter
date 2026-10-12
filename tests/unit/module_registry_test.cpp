#include "runtime/modules/module_registry.hpp"
#include "runtime/modules/module_resolver.hpp"
#include "runtime/core/module.hpp"
#include "diagnostics/runtime_error.hpp"
#include <iostream>
#include <stdexcept>

static void check(bool value)
{
    if (!value)
        throw std::runtime_error("registry assertion failed");
}
template <class F>
static void rejects(F f)
{
    try
    {
        f();
    }
    catch (const std::exception &)
    {
        return;
    }
    throw std::runtime_error("invalid registry operation accepted");
}
int main()
{
    try
    {
        ModuleRegistry registry;
        int calls = 0;
        registry.registrar("unit", {"alias"}, [&]
                           { ++calls; return std::make_unique<Module>("unit"); });
        check(registry.resolver("unit") == registry.resolver("alias"));
        check(calls == 1 && registry.instancias() == 1);
        rejects([&]
                { registry.registrar("other", {"alias"}, []
                                     { return std::make_unique<Module>("other"); }); });
        check(!registry.possui("other"));
        rejects([&]
                { registry.resolver("missing"); });
        registry.registrar("time", {"tempo"}, []
                           { return std::make_unique<Module>("time"); }, false);
        check(registry.possui("tempo") && !registry.possui("tempo", true));
        ModuleResolver resolver(registry);
        check(resolver.carregar("#alias") == registry.resolver("unit"));
        rejects([&]
                { resolver.carregar("unit"); });
        rejects([&]
                { resolver.carregar("#time"); });
        int attempts = 0;
        registry.registrar("retry", {}, [&]() -> std::unique_ptr<Module>
                           {
            if (++attempts == 1) throw std::runtime_error("first factory failure");
            return std::make_unique<Module>("retry"); });
        rejects([&]
                { registry.resolver("retry"); });
        check(registry.resolver("retry") && attempts == 2);
        registry.registrar("null", {}, []
                           { return std::unique_ptr<Module>(); });
        rejects([&]
                { registry.resolver("null"); });
        registry.registrar("cycle", {}, [&]() -> std::unique_ptr<Module>
                           { registry.resolver("cycle"); return {}; });
        rejects([&]
                { registry.resolver("cycle"); });
        rejects([&]
                { registry.resolver("cycle"); });
        ModuleRegistry independent;
        independent.registrar("unit", {}, []
                              { return std::make_unique<Module>("unit"); });
        check(independent.resolver("unit") != registry.resolver("unit"));
        std::cout << "MODULE_REGISTRY_OK\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what();
        return 1;
    }
}
