#pragma once

#include "runtime/core/module.hpp"

class SystemModule
{
public:
    // Cria a árvore global system/sistema, sem necessidade de importação.
    static Module* criar();
};
