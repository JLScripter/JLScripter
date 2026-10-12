#pragma once
#include <filesystem>
#include <string>
#include <vector>
// CLI and REPL use a single persistent package manager.
class PackageManager
{
public:
    int run(const std::string &command, const std::vector<std::string> &arguments);
    static std::vector<std::string> verifyProject(const std::filesystem::path &start = {});
    static void bundleProject(const std::filesystem::path &start, const std::filesystem::path &destination);
};
