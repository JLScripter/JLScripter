#pragma once
#include <string>
#include <vector>
namespace jls::repl
{
// Presentation-only: ignores quoted text and comments, never executes code.
std::vector<std::size_t> matchingBrackets(const std::string& text, std::size_t cursor);
}
