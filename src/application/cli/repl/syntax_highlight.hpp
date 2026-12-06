#pragma once
#include <string>
#include <vector>

namespace jls::repl
{
// Presentation only. Keywords/builtins are supplied by the actual language.
std::string highlightSource(const std::string& text,const std::vector<std::string>& builtins,
                            const std::vector<std::string>& commands = {},
                            const std::vector<std::string>& bindings = {});
}
