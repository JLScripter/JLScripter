#pragma once

#include "../../runtime/value.hpp"

#include <string>
#include <vector>

namespace StyleSchema
{
enum class Kind
{
    Dimension,
    Color,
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
};

Property resolve(const std::string &name);
void validate(const Property &property, const Value &value);
std::vector<std::string> spacingSides(const std::string &canonical);
}
