#pragma once
#include "runtime/concurrency/async_value.hpp"
class Module;
class TimeRuntime;
namespace WhatsAppLocal {
void registerMethods(Module& module, std::shared_ptr<AsyncContext> context, TimeRuntime* time);
}
