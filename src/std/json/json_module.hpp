#pragma once

#include "../../runtime/module.hpp"

// Modulo oficial #json: parsing e serializacao JSON nativos.
// json.parsear(texto) / json.stringificar(valor) / json.validar(texto)
class JsonModule
{
public:
    static Module *criar();
};
