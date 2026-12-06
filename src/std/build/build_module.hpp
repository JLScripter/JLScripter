#pragma once

#include "runtime/modules/official_modules.hpp"

class Module;

namespace BuildModule {
Module* criar(ModuleCallbackFactory callback);
}
