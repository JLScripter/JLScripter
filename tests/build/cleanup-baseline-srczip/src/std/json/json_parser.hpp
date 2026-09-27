#pragma once
#include "../../runtime/value.hpp"
#include <string>

// Parser/escritor JSON compartilhado: usado pelo modulo oficial #json e
// pelos resultados do driver SQL. Lanca std::runtime_error com a posicao
// exata quando o texto nao for JSON valido.
//
// Numeros viram NUMBER, true/false viram BOOLEAN, null vira NULL_VALUE,
// objetos viram OBJECT e arrays viram LISTA.

Value jsonParsear(const std::string &texto);
std::string jsonStringificar(const Value &valor);
