#pragma once
#include "runtime/core/value.hpp"
namespace Calc::Finance {
Value future(const Value &options, bool simple = false);
Value present(const Value &options);
Value npv(const Value &flows, const Value &rate);
Value irr(const Value &flows, const Value *options = nullptr);
Value schedule(const Value &options, bool sac);
} // namespace Calc::Finance
