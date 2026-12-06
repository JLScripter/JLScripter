#pragma once
#include "diagnostics/jerror.hpp"
namespace jls::repl
{
class ReplDiagnosticRenderer
{
public:
    static void render(const JLErrorDiagnostic& error,const std::string& source);
};
}
