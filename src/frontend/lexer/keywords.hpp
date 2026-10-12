#pragma once

#include <string>
#include <unordered_map>

#include "frontend/lexer/token.hpp"

namespace Keywords
{

    extern const std::unordered_map<std::string, TokenType> tabela;

    bool existe(const std::string& palavra);

    TokenType obter(const std::string& palavra);

}