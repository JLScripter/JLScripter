#pragma once
#include "runtime/core/value.hpp"
#include <memory>
class StyleMetadata;
namespace CliSession {
struct ParsedLine {
  std::vector<std::string> words;
  bool complete = true;
};
ParsedLine parse(const std::string &line);
class StyleScope {
  bool active = false;

public:
  explicit StyleScope(std::shared_ptr<const StyleMetadata> style);
  ~StyleScope();
};
} // namespace CliSession
