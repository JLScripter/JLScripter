#pragma once

#include "../../runtime/native_object.hpp"
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include "../../runtime/value.hpp"

struct UIElement final : NativeObject
{
    std::string elementType;
    std::string text;
    std::unordered_map<std::string, Value> attributes;
    std::vector<std::shared_ptr<UIElement>> children;

    UIElement(std::string type, std::string content, std::unordered_map<std::string, Value> attrs,
              std::vector<std::shared_ptr<UIElement>> nodes)
        : NativeObject("ui-element"), elementType(std::move(type)), text(std::move(content)),
          attributes(std::move(attrs)), children(std::move(nodes)) {}
    std::string representar() const override { return "[UI " + elementType + "]"; }
};
