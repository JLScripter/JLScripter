#pragma once
#include "runtime/core/value.hpp"
#include <string>

namespace jls::password {
std::string hash(const std::string &password, const Value &options);
bool verify(const std::string &password, const std::string &record);
} // namespace jls::password
