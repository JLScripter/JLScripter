#pragma once
#include <string>
#include <vector>

// Passive metadata. Never evaluates a property, callback or native object.
struct SessionBinding
{
    std::string name;
    std::string type;
    bool module = false;
};
