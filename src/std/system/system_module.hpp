#pragma once

#include "../../runtime/module.hpp"

class SystemModule
{
public:
    // Cria a árvore global system/sistema, sem necessidade de importação.
    static Module* criar();
};
