#pragma once

#include <cstddef>
#include <limits>
#include <string>

class Module;
class Value;

class FileModule
{
public:
    static Module *criar();
    // Shared binary backend for composing native modules without constructing
    // a second registry or converting binary files to text.
    static Value readBytes(const std::string &path,
                          std::size_t maxBytes = std::numeric_limits<std::size_t>::max());
};
