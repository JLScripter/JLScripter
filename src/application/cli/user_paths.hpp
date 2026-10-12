#pragma once

#include <filesystem>

class UserPaths
{
public:
    static std::filesystem::path settings();
    static std::filesystem::path history();
    static std::filesystem::path updateCache();
    static std::filesystem::path packageCache();
};
