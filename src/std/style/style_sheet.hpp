#pragma once
#include "runtime/core/native_object.hpp"
#include "std/style/style_object.hpp"
#include <memory>
#include <unordered_set>
#include <vector>

class StyleSheet final : public NativeObject {
public:
  enum class Selector { Element, Class, Id };
  struct Rule {
    Selector selector;
    std::string name;
    std::shared_ptr<StyleObject> style;
    std::string pseudo = {};
  };
  explicit StyleSheet(std::vector<Rule> values)
      : NativeObject("style-sheet"), rules(std::move(values)) {}
  std::shared_ptr<StyleObject>
  resolve(const std::string &element, const std::string &classes,
          const std::string &id,
          const std::shared_ptr<StyleObject> &direct = nullptr,
          const std::unordered_set<std::string> &states = {}) const;
  const std::vector<Rule> &entries() const { return rules; }
  std::string representar() const override {
    return "[StyleSheet: " + std::to_string(rules.size()) + " regras]";
  }

private:
  std::vector<Rule> rules;
};
