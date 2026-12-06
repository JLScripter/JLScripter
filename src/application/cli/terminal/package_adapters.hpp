#pragma once

#include <string>
#include <vector>

namespace jls::shell
{
bool usesExternalPackageManager(const std::vector<std::string>& arguments);
int packageCommand(const std::vector<std::string>& arguments);
}

