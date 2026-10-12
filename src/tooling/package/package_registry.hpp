#pragma once
#include "tooling/package/package_metadata.hpp"
#include <memory>

namespace jls::packages {
class RegistryClient {
public:
    virtual ~RegistryClient() = default;
    virtual std::vector<Package> catalog() const = 0;
};
class PackageRegistry {
public:
    explicit PackageRegistry(const std::string& source);
    const std::vector<Package>& catalog() const { return packages; }
    std::vector<Package> resolve(const std::map<std::string,std::string>& roots,
        const std::vector<Package>& locked, bool update) const;
private:
    std::unique_ptr<RegistryClient> client;
    std::vector<Package> packages;
};
std::string registrySource(const std::filesystem::path& root, const std::string& explicitSource);
}
