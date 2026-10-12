#pragma once

#include <string>

#include "frontend/lexer/scanner.hpp"
#include "frontend/lexer/token.hpp"
#include "frontend/lexer/keywords.hpp"

class Literals
{
private:

    Scanner& scanner;

public:

    Literals(Scanner& scanner);

    Token numero();

    Token string();

    Token identificador();

};