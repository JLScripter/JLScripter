#pragma once

#include <filesystem>
#include <string>
#include <vector>

class ASTNode;

namespace jls::libraries {
struct Binding { std::string module; std::string alias; std::filesystem::path manifest; };

std::vector<Binding> explicitBindings(const std::filesystem::path &path);
std::filesystem::path entryFor(const std::filesystem::path &path);

// Discover textual manifests beside the program. Existing binary JLSB files
// are never interpreted as manifests or executed.
std::vector<Binding> bindingsFor(const std::filesystem::path &source, const std::vector<ASTNode *> &tree);
}
