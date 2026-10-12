#pragma once

#include <vector>
#include <string>

#include "frontend/lexer/token.hpp"
#include "frontend/lexer/scanner.hpp"
#include "frontend/lexer/literals.hpp"
#include "frontend/lexer/comments.hpp"
#include "frontend/lexer/operators.hpp"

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