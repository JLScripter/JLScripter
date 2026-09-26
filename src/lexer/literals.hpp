#pragma once

#include <string>

#include "scanner.hpp"
#include "token.hpp"
#include "keywords.hpp"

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