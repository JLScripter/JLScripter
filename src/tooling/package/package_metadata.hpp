#pragma once
#include "runtime/core/value.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace jls::packages {
struct Provider { std::string id, kind, entry; };
struct Package {
    std::string name, version, type, integratesWith, description, author, license;
    std::string jlsVersion, entry, source, sha256;
    std::uintmax_t size = 0;
    std::vector<std::string> platforms, architectures, modules;
    std::vector<Provider> provides;
    std::map<std::string, std::string> dependencies, files;
};
// Holds the shared JSON Value tree returned by the runtime parser. Values
// selected from a document retain their children after the document is gone.
class JsonDocument {
public:
    Value value;
    explicit JsonDocument(const std::string& text);
    ~JsonDocument();
    JsonDocument(const JsonDocument&) = delete;
    JsonDocument& operator=(const JsonDocument&) = delete;
};
Value field(const Value&, const std::string&);
std::string textField(const Value&, const std::string&, bool required = false);
std::vector<std::string> stringsField(const Value&, const std::string&);
std::map<std::string,std::string> mapField(const Value&, const std::string&);
std::string readText(const std::filesystem::path&, std::uintmax_t limit = 4 * 1024 * 1024);
void writeText(const std::filesystem::path&, const std::string&);
std::string quote(const std::string&);
std::string mapJson(const std::map<std::string,std::string>&);
void validateName(const std::string&);
bool isOfficialModule(const std::string&);
std::filesystem::path projectRoot(const std::filesystem::path& start = {});
std::string currentPlatform();
std::string currentArchitecture();
bool versionMatches(const std::string& version, const std::string& range);
bool versionLess(const std::string& left, const std::string& right);
Package parsePackage(const Value&, bool distribution = true);
std::string packageJson(const Package&, bool distribution = true, bool integrity = false);
void checkCompatibility(const Package&);
std::vector<Package> readLock(const std::filesystem::path& root);
void verifyInstalled(const std::filesystem::path& root, const Package&);
}
