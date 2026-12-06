#pragma once
#include "runtime/core/value.hpp"
#include <string>
namespace jls::logging {
std::string redact(const std::string& text);
Value redact(const Value& value);
}
