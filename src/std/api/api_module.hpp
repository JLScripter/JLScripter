#pragma once

#include "../../runtime/module.hpp"

// Modulo oficial #api: servidor HTTP embutido e cliente HTTP nativo.
// Disponivel por import #api (ou globalmente via api()/criarApi()).
class ApiModule
{
public:
    static Module *criar();
};
