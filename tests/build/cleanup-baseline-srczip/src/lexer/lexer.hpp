#pragma once

#include <vector>
#include <string>

#include "token.hpp"
#include "scanner.hpp"
#include "literals.hpp"
#include "comments.hpp"
#include "operators.hpp"

class Lexer
{
private:

    Scanner scanner;

    Literals literals;

    Comments comments;

    Operators operators;

    std::vector<Token> tokens;

public:

public:

    Lexer(const std::string& codigo);


    std::vector<Token> analisar();

};