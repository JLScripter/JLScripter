#pragma once
#include "runtime/core/value.hpp"
#include <string>
#include <vector>

namespace Collections { struct Method; }
namespace NativeText
{
constexpr std::size_t maxBytes = 8 * 1024 * 1024;
constexpr std::size_t maxListItems = 65536;
Value call(const Value& receiver, const Collections::Method& method, const std::vector<Value>& args);
Value character(const Value& receiver, const Value& index);
}
