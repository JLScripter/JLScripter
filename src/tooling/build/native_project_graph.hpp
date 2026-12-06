#pragma once

#include <filesystem>
#include <string>

namespace NativeBuild {
struct Plan;

// The source recipe is only applicable to the official JLScript checkout.
bool hasProjectRecipe(const std::filesystem::path& root);
Plan projectGraph(const std::filesystem::path& root,
                  const std::string& target, const std::string& profile);
}
