#pragma once

#include "application/cli/repl/line_editor.hpp"
#include <filesystem>
#include <chrono>
#include "application/cli/command_router.hpp"

namespace jls::repl
{
class CompletionEngine
{
public:
    using RuntimeCandidates=std::function<std::vector<std::string>(const std::string&)>;
    using PackageCandidates=std::function<std::vector<std::string>()>;
    using KindProvider=std::function<std::string(const std::string&)>;
    CompletionEngine(RuntimeCandidates runtime, std::vector<std::string> commands, PackageCandidates packages = {},
                     std::vector<CliCommand> metadata = {}, std::vector<std::string> history = {}, KindProvider kind = {});
    CompletionResult complete(const std::string& source, std::size_t cursor);
private:
    RuntimeCandidates runtime;
    PackageCandidates packages;
    std::vector<std::string> commands;
    std::vector<CliCommand> metadata;
    std::vector<std::string> history;
    KindProvider kind;
    CompletionResult classify(CompletionResult result, const std::string& prefix);
    std::filesystem::path cachedDirectory;
    std::vector<std::filesystem::directory_entry> paths;
    std::chrono::steady_clock::time_point cachedAt{};
    CompletionResult completePath(const std::string& source, std::size_t cursor, std::size_t start);
};
}
