#pragma once
#include <filesystem>
#include <string>
namespace jls::packages {
std::string sha256File(const std::filesystem::path&);
void requireSafeRelative(const std::string&);
void requireSafeTree(const std::filesystem::path&);
class PackageDownloader {
public:
    static std::filesystem::path fetch(const std::string& source,const std::string& sha256,
        std::uintmax_t expectedSize,const std::filesystem::path& staging);
};
class PackageInstaller {
public:
    static void extract(const std::filesystem::path& archive,const std::filesystem::path& destination);
};
}
