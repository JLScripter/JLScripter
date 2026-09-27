#pragma once

#include <filesystem>
#include <optional>
#include <string>

struct JlsProjectManifest
{
    std::string name;
    std::filesystem::path entry = "app.jls";
    std::string version = "1.0.0";
    std::string device = "desktop";
    std::string target = "windows";
    std::string orientation = "landscape";
    std::string icon;
    std::string packageId;
    std::optional<int> width;
    std::optional<int> height;
    std::filesystem::path root;
};

namespace ProjectManifest
{
std::optional<JlsProjectManifest> find(const std::filesystem::path &start = std::filesystem::current_path());
JlsProjectManifest load(const std::filesystem::path &file);
void save(const std::filesystem::path &file, const JlsProjectManifest &manifest);
std::filesystem::path resolveEntry(const std::optional<JlsProjectManifest> &manifest,
                                   const std::string &explicitEntry);
}
