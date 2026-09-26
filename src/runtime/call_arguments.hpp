#pragma once

#include "value.hpp"

#include <string>
#include <unordered_map>
#include <vector>

struct CallArguments
{
    std::vector<Value> positional;
    std::unordered_map<std::string, Value> named;

    bool hasNamed() const { return !named.empty(); }
};
