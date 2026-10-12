#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace jls::packages {
struct InstalledProvider {
    std::string package, version, id, kind;
    std::filesystem::path root, entry;
};
// Reads the same verified lockfile installed by PackageManager. No second store.
class IntegrationRegistry {
public:
    static std::optional<InstalledProvider> find(const std::string& capability,
        const std::filesystem::path& start = {});
    static std::optional<InstalledProvider> module(const std::string& name,
        const std::filesystem::path& start = {});
    static std::filesystem::path context();
    static void setContext(const std::filesystem::path& start);
};
}
