#pragma once

#include <string>
#include <vector>

struct ToolchainItem { std::string name; std::string path; bool available = false; };
struct TargetToolchain { std::string target; bool ready = false; std::string status; std::vector<ToolchainItem> tools; };

namespace ToolchainManager
{
TargetToolchain inspect(const std::string &target);
std::vector<TargetToolchain> all();
}
