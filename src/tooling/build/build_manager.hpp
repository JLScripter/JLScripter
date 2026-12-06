#pragma once

#include "tooling/build/project_manifest.hpp"

#include <filesystem>
#include <optional>
#include <string>

enum class BuildMode { Debug, Release };

struct BuildRequest
{
    std::filesystem::path entry;
    std::string target;
    BuildMode mode = BuildMode::Release;
    std::optional<JlsProjectManifest> project;
    bool verbose = false;
    std::filesystem::path output;
    bool disc = false;
};

struct BuildResult
{
    std::filesystem::path artifact;
    std::string target;
};

class BuildManager
{
public:
    static BuildResult build(const BuildRequest &request);
    static void clean(const std::filesystem::path &root, bool all);
};
