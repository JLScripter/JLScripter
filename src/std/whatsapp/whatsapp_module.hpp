#pragma once
#include "runtime/core/module.hpp"
#include "runtime/concurrency/async_value.hpp"
class TimeRuntime;
class WhatsAppModule { public: static Module* criar(std::shared_ptr<AsyncContext> context = {}, TimeRuntime* time = nullptr); };
