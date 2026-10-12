#pragma once

#include <string>

enum class SourceState
{
    Complete,
    Incomplete,
    Invalid
};

class SourceCompleteness
{
public:
    static SourceState classify(const std::string& source);
};
