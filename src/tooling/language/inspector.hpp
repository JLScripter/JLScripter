#pragma once
#include "runtime/core/value.hpp"
#include "runtime/modules/library_manifest.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace jls::inspection {
struct Options {
  bool deep = false, tokens = false, ast = false, symbols = false;
  std::string backend = "interpreter";
  std::size_t maxFiles = 256, maxBytes = 20 * 1024 * 1024;
};
struct Result {
  Value report;
  bool success = false;
  std::vector<std::filesystem::path> files;
  std::map<std::filesystem::path, std::vector<libraries::Binding>> manifestBindings;
};
Value libraryNames();
Value documentation(const std::string &name);
Result inspect(const std::filesystem::path &entry, const Options &options = {});
Result inspectSource(const std::string &source,
                     const std::string &name = "<memory>",
                     const Options &options = {});
Value tokens(const std::string &source, const std::string &name = "<memory>");
Value fixes(const std::filesystem::path &entry, bool apply);
std::vector<std::filesystem::path>
sourceFiles(const std::filesystem::path &path);
} // namespace jls::inspection
