#pragma once
#include "runtime/core/value.hpp"
class CliApp;
namespace CliTesting {
Value run(CliApp &app, const Value &options);
}
