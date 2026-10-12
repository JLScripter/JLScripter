#pragma once

#include "application/ai/jlai_engine.hpp"

#include <string>

class JlaiRenderer
{
public:
    static JlaiResponse consultar(
        const std::string& pergunta,
        const std::string& contextoAdicional = "",
        bool debug = false
    );
    static JlaiResponse explicarUltimoErro();
    static void imprimirResposta(const JlaiResponse& resposta);
    static bool ehComando(const std::string& entrada);
};
