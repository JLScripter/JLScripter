#pragma once
#include "runtime/core/value.hpp"
#include <string>
namespace JsonFormat {
std::string stringify(const Value& value, bool pretty=false, unsigned indent=2, bool sorted=false);
}
