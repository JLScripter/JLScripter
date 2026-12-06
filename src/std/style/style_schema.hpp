#pragma once

#include "runtime/core/value.hpp"

#include <string>
#include <optional>
#include <utility>
#include <vector>

namespace StyleSchema
{
    enum class Kind
    {
        Dimension,
        Color,
        Boolean,
        Opacity,
        Spacing,
        Text,
        Layout,
        Position,
        State,
        Transition,
        Transform,
        Shadow,
        Responsive,
        Generic
    };

    struct Property
    {
        std::string canonical;
        Kind kind;
        bool nativeSupported = true;
        std::string name;
        std::vector<std::string> aliases;
        std::vector<std::string> contexts;
        std::vector<std::string> renderers;
        std::string valueType;
        std::string description;
        std::optional<Value> defaultValue;

        Property(std::string canonicalName, Kind propertyKind, bool native = true)
            : canonical(std::move(canonicalName)), kind(propertyKind), nativeSupported(native) {}
    };

    Property resolve(const std::string &name);
    bool supportsContext(const Property &property, const std::string &context);
    std::vector<Property> propertiesForContext(const std::string &context);
    void validate(const Property &property, const Value &value);
    std::vector<std::string> spacingSides(const std::string &canonical);
}
