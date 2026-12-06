#include "application/ai/tools/tool_manager.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
int main()
{
    const auto root = fs::temp_directory_path() / fs::u8path("jls-tool-boundary-" +
                                                             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    const auto check = [](bool value)
    { if (!value) throw std::runtime_error("Tool workspace boundary failed"); };
    try
    {
        auto &tools = ToolManager::instance();
        tools.setWorkspaceRoot(root);
        check(tools.isPathAllowed(root));
        check(tools.isPathAllowed("safe.txt"));
        check(tools.isPathAllowed(root / fs::u8path("a\xC3\xA7\xC3\xA3o/file.txt")));
        check(!tools.isPathAllowed(fs::path{}));
        check(!tools.isPathAllowed(root.parent_path() / "private.txt"));
        check(!tools.isPathAllowed("../private.txt"));
        check(!tools.isPathAllowed(fs::path(root.native() + fs::path("-other/private.txt").native())));
        check(!tools.isPathAllowed(fs::u8path(std::string("safe\0other", 10))));
#ifdef _WIN32
        check(!tools.isPathAllowed(root / "safe.txt:stream"));
#endif
        std::error_code error;
        fs::create_directory_symlink(root.parent_path(), root / "escape", error);
        if (!error)
            check(!tools.isPathAllowed(root / "escape/private.txt"));
        else
            std::cout << "Symlink fixture unavailable; lexical boundaries tested.\n";
        fs::remove_all(root);
        std::cout << "Tool workspace canonical, Unicode, NUL and prefix boundaries PASS\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored;
        fs::remove_all(root, ignored);
        return 1;
    }
}
