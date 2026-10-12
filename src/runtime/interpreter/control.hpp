#pragma once

#include "runtime/core/value.hpp"

// Sinaliza interrupção de um loop (break).
class BreakException
{
};

// Sinaliza "continue": pula o restante do corpo do loop e segue para a
// proxima iteracao (incremento no for, condicao no while).
class ContinueException
{
};

// Sinaliza um "retorne <valor>" explícito: interrompe a execução do corpo
// da função e carrega o valor de retorno. Distinto de BreakException para
// que return atravesse loops sem ser confundido com break.
class ReturnException : public std::exception
{
public:
    Value valor;

    explicit ReturnException(Value v)
        : valor(std::move(v))
    {
    }

    const char* what() const noexcept override
    {
        return "retorne fora de uma funcao.";
    }
};
