#pragma once
#include <istream>
namespace jls::io {
// Test input is explicitly scoped to its calling thread. Console hosts keep
// their native Unicode/cooked reader outside this scope.
inline thread_local std::istream *inputOverride=nullptr;
struct InputScope {
    std::istream *previous=inputOverride;
    explicit InputScope(std::istream &input){inputOverride=&input;}
    ~InputScope(){inputOverride=previous;}
};
}
