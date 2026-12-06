#pragma once
#include <string>
#include <cstdint>
#include "runtime/core/value.hpp"
class Module;
namespace FsOperations {
void registerMethods(Module& module);
std::uintmax_t removeDirectory(const std::string& path,bool recursive);
bool recursiveRemoval(const Value& options);
bool createDirectory(const std::string& path,bool recursive=true);
Value listNames(const std::string& path);
bool copyDirectory(const std::string& source,const std::string& destination);
bool movePath(const std::string& source,const std::string& destination);
std::string currentDirectory();
std::string changeDirectory(const std::string& path);
}
