#pragma once
#include "runtime/files/file_service.hpp"
#include "runtime/core/value.hpp"
class Module;
class FileCoreModule
{
public:
    static Module* criar();
};
namespace jls::files
{
void registerMethods(Module& module, bool preserveExisting = false);
Value metadataValue(const Metadata& info);
}
