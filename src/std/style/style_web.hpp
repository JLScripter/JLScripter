#pragma once
#include "std/style/style_registry.hpp"
#include <string>
namespace StyleWeb {
std::string declarations(const StyleObject &style);
std::string rules(const StyleObject &style, const std::string &selector);
std::string sheet(const StyleSheet &sheet);
std::string registry(const StyleRegistry::Snapshot &snapshot);
std::string base();
} // namespace StyleWeb
