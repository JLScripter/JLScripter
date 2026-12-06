#pragma once
#include "application/cli/repl/terminal_settings.hpp"
#include <filesystem>
#include <chrono>
#include <string>

namespace jls::repl
{
struct ProjectContext
{
    std::filesystem::path cwd, root;
    std::string project, branch;
};
class PromptRenderer
{
public:
    const ProjectContext& context(bool git = true);
    std::string render(const TerminalSettings& settings, bool ai, bool debug,
                       std::size_t multiline = 0, bool editor = false, int columns = 80);
private:
    ProjectContext cached;
    std::chrono::steady_clock::time_point refreshed{};
    bool cachedGit = false;
};
std::string safeMetadata(const std::string& text);
}
