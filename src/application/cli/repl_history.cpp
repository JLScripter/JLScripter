#include "application/cli/repl_history.hpp"

#include "application/cli/user_paths.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

void ReplHistory::load()
{
    commands.clear();
    std::ifstream file(UserPaths::history(), std::ios::binary);
    std::string line;
    while (commands.size() < 500 && std::getline(file, line))
        if (!line.empty() && line.size() <= 4096) commands.push_back(line);
}

void ReplHistory::add(const std::string& command)
{
    if (command.empty() || command.size() > 4096 || isSensitive(command)) return;
    if (!commands.empty() && commands.back() == command) return;
    commands.push_back(command);
    if (commands.size() > 500) commands.erase(commands.begin(), commands.begin() + (commands.size() - 500));
    save();
}

const std::vector<std::string>& ReplHistory::entries() const noexcept
{
    return commands;
}

bool ReplHistory::isSensitive(const std::string& command)
{
    std::string lower = command;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    });
    for (const char* marker : {"senha", "password", "secret", "token", "api_key", "apikey", "chave_privada"})
        if (lower.find(marker) != std::string::npos) return true;
    return false;
}

void ReplHistory::save() const
{
    const fs::path destination = UserPaths::history();
    std::error_code error;
    fs::create_directories(destination.parent_path(), error);
    if (error) return;
    const fs::path temporary = destination.string() + ".tmp";
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) return;
    for (const std::string& command : commands) file << command << '\n';
    file.close();
#ifdef _WIN32
    MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    fs::rename(temporary, destination, error);
#endif
}
