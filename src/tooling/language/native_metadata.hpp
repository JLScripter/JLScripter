#pragma once
#include "runtime/core/native_object.hpp"
#include <string>
#include <vector>

namespace jls::metadata
{
// Shared, generated public interface names. No getter/method execution.
std::vector<std::string> nativeMembers(const NativeObject& object);
// Data only, shared with the editor catalog; never constructs native modules.
const char *inspectionCatalog();
}
