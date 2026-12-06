#include "application/dev/native_release.hpp"
int main(int argc, char** argv) {
    std::vector<std::string> args(argv, argv + argc);
    if (args.size() > 1 && (args[1] == "update" || args[1] == "release"))
        return NativeRelease::execute(args);
    return NativeBuild::execute(args);
}
