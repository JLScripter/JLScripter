#pragma once
#include "runtime/core/value.hpp"
#include "diagnostics/runtime_error.hpp"
#include <string>
#include <stdexcept>

class JsonParseError : public JLRuntimeError
{
public:
    const std::size_t offset, line, column;
    JsonParseError(const std::string& message, std::size_t offset, std::size_t line, std::size_t column)
        : JLRuntimeError(JLErrorCode::ARGUMENT, message, "json.parse", "text"), offset(offset), line(line), column(column) {}
};

// Parser/escritor JSON compartilhado: usado pelo modulo oficial #json e
// pelos resultados do driver SQL. Lanca std::runtime_error com a posicao
// exata quando o texto nao for JSON valido.
//
// Numeros viram NUMBER, true/false viram BOOLEAN, null vira NULL_VALUE,
// objetos viram OBJECT e arrays viram LISTA.

Value jsonParsear(const std::string &texto);
std::string jsonStringificar(const Value &valor);
