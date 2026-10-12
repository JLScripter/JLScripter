#pragma once

#include "frontend/lexer/scanner.hpp"
#include "frontend/lexer/token.hpp"

class Operators
{
private:

    Scanner& scanner;

public:

    Operators(Scanner& scanner);

    Token operador();

};