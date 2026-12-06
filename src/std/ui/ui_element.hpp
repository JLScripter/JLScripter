#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct UIElement final : NativeObject {
  std::string elementType;
  std::string text;
  std::shared_ptr<const StyleMetadata> textStyle;
  std::unordered_map<std::string, Value> attributes;
  std::vector<std::shared_ptr<UIElement>> children;
  std::unordered_map<std::string, std::function<void(const Value &)>> events;
  // Runtime attachment belongs to the root and is never sent to DOM/GUI.
  std::function<void()> service;
  std::string sourceDirectory;

  UIElement(std::string type, std::string content,
            std::unordered_map<std::string, Value> attrs,
            std::vector<std::shared_ptr<UIElement>> nodes,
            std::shared_ptr<const StyleMetadata> presentation = {})
      : NativeObject("ui-element"), elementType(std::move(type)),
        text(std::move(content)), textStyle(std::move(presentation)),
        attributes(std::move(attrs)), children(std::move(nodes)) {}
  std::string representar() const override {
    return "[UI " + elementType + "]";
  }
};
