#pragma once
#include "runtime/core/value.hpp"
#include <cstdint>
namespace jls::time
{
inline constexpr const char *defaultHourFormat = "HH'h'mm'min'ss's'";
Value civilDate(std::int64_t epochMs, bool english, bool bilingual = false);
std::string formatHour(std::int64_t epochMs, const std::string &pattern = defaultHourFormat);
}
