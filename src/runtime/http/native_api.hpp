#pragma once
#include <memory>
class Module;
class AsyncContext;
namespace NativeApi
{
    // Adds the callable client to the existing, cached #api module.
    void registrar(Module &module, const std::shared_ptr<AsyncContext> &context);
}
