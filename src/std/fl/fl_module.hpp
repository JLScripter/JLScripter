#pragma once
#include <functional>
class Module;
class FlModule {
public:
    static Module *criar(std::function<bool()> audioImported);
};
