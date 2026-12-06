#pragma once
#include "runtime/core/value.hpp"
#include <functional>
#include <string>
class TimeRuntime;
namespace FsWatcher {
using Callback=std::function<Value(const std::vector<Value>&)>;
Value create(const std::string& path,Callback callback,TimeRuntime& time,bool recursive=false);
}
