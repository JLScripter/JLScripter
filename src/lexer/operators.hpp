#pragma once

#include "scanner.hpp"
#include "token.hpp"

class Operators
{
private:

    Scanner& scanner;

public:

    Operators(Scanner& scanner);

    Token operador();

};