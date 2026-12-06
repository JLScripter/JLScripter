#pragma once

#include <string>
#include <unordered_set>
#include <vector>

class Value;

// Shared by the contextual parser, runtime validation and renderer. No Win32 dependency.
namespace UIElements
{
    enum class Renderer
    {
        Container,
        Text,
        Button,
        Edit,
        Select,
        Choice,
        Progress,
        Separator,
        Image,
        Metadata,
        Unsupported
    };
    enum class AttributeKind
    {
        Text,
        Boolean,
        Number,
        Scalar,
        Dimension,
        Style,
        Event
    };
    struct Definition
    {
        std::string canonicalName;
        std::string category;
        bool allowsText = false;
        bool allowsChildren = false;
        bool voidElement = false;
        Renderer renderer = Renderer::Unsupported;
        std::unordered_set<std::string> allowedChildren;
    };
    const Definition *find(const std::string &name);
    const Definition &require(const std::string &name);
    // Shared by DOM construction and type selectors; custom JLScript tags
    // must resolve to the same HTML element in both paths.
    std::string webTagName(const std::string &name);
    std::string attributeName(const std::string &name);
    AttributeKind attribute(const std::string &element, const std::string &name);
    bool booleanAttribute(const std::string &name);
    bool validAttributeValue(AttributeKind kind, const Value &value);
    std::string inputType(const std::string &name);
    std::vector<std::string> names();
}
