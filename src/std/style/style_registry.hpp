#pragma once

#include "std/style/style_object.hpp"
#include "std/style/style_sheet.hpp"
#include <memory>
#include <string>
#include <unordered_map>

namespace StyleRegistry {
struct Snapshot {
  std::vector<StyleSheet::Rule> rules;
};
Snapshot snapshot();
void reset();
void setClass(const std::string &name, std::shared_ptr<StyleObject> style);
void setType(const std::string &name, std::shared_ptr<StyleObject> style);
void setId(const std::string &name, std::shared_ptr<StyleObject> style);
std::shared_ptr<StyleObject>
resolve(const std::string &type, const std::string &classes,
        const std::string &id,
        const std::shared_ptr<StyleObject> &direct = nullptr);
std::shared_ptr<StyleObject>
compose(const std::shared_ptr<StyleObject> &base,
        const std::shared_ptr<StyleObject> &overlay);
} // namespace StyleRegistry
