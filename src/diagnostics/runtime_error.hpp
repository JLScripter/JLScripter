#pragma once

#include "diagnostics/jerror.hpp"
#include <stdexcept>
#include <string>
#include <utility>

// Categoria e contexto sobrevivem a callbacks/imports; what() e apenas texto.
class JLRuntimeError : public std::runtime_error
{
public:
  JLErrorCode code;
  std::string category;
  std::string function;
  std::string parameter;
  std::string expected;
  std::string received;
  std::string value;
  std::string hint;
  std::string cause;
  // Location in a data document (CSV/XML), distinct from the calling JLS source.
  std::string sourceFile;
  int sourceLine = 0, sourceColumn = 0;
  bool sourceIsData = true;

  JLRuntimeError(JLErrorCode code, std::string message,
                 std::string function = {}, std::string parameter = {},
                 std::string expected = {}, std::string received = {},
                 std::string value = {}, std::string hint = {}, std::string cause = {})
      : std::runtime_error(std::move(message)), code(code),
        category(code == JLErrorCode::ARGUMENT ? "argument" : code == JLErrorCode::TYPE   ? "type"
                                                          : code == JLErrorCode::SYNTAX   ? "syntax"
                                                          : code == JLErrorCode::INTERNAL ? "internal"
                                                                                          : "runtime"),
        function(std::move(function)), parameter(std::move(parameter)),
        expected(std::move(expected)), received(std::move(received)),
        value(std::move(value)), hint(std::move(hint)), cause(std::move(cause)) {}
};
