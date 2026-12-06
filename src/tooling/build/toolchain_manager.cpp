#include "tooling/build/toolchain_manager.hpp"
#include "platform/external_process.hpp"

#include <cstdlib>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;
namespace
{
    ToolchainItem tool(const std::string &name, const std::vector<std::string> &executables,
                       const std::vector<std::string> &extra = {})
    {
        ToolchainItem result{name, ExternalProcess::localizar(executables, extra), false};
        result.available = !result.path.empty();
        return result;
    }

    std::string env(const char *name)
    {
        const char *value = std::getenv(name);
        return value ? value : "";
    }
}

TargetToolchain ToolchainManager::inspect(const std::string &target)
{
    if(target=="windows-x64") {
#if defined(_WIN64)
        return {target,true,"Ready (packaged runtime, no C++ compiler required)",{}};
#else
        return {target,false,"Requires the Windows x64 JLScript runtime",{}};
#endif
    }
    if (target == "windows")
    {
        TargetToolchain result{"windows", false, "", {}};
        result.tools = {tool("CMake", {"cmake.exe"}), tool("C++ Compiler", {"c++.exe", "g++.exe", "clang++.exe", "cl.exe"})};
        result.ready = result.tools[0].available && result.tools[1].available;
        result.status = result.ready ? "Ready" : "Missing toolchain";
        return result;
    }
    if (target == "web")
        return {"web", false, "Planned (WebRenderer not implemented yet)", {}};
    if (target == "android" || target == "android-tv")
    {
        const std::string sdk = !env("ANDROID_SDK_ROOT").empty() ? env("ANDROID_SDK_ROOT") : env("ANDROID_HOME");
        const std::string ndk = env("ANDROID_NDK_HOME");
        TargetToolchain result{target, false, "", {}};
        result.tools = {
            tool("JDK", {"java.exe", "java"}),
            {"Android SDK", sdk, !sdk.empty() && fs::is_directory(fs::u8path(sdk))},
            {"Android NDK", ndk, !ndk.empty() && fs::is_directory(fs::u8path(ndk))},
            tool("Gradle", {"gradle.bat", "gradle"}),
            tool("ADB", {"adb.exe", "adb"}, {sdk.empty() ? "" : (fs::u8path(sdk) / "platform-tools" / "adb.exe").string()})};
        result.ready = true;
        for (const auto &item : result.tools)
            result.ready = result.ready && item.available;
        result.status = result.ready ? "Toolchain detected; Android backend planned" : "Missing toolchain";
        return result;
    }
    if (target == "ios" || target == "ipados" || target == "macos")
        return {target, false, "Requires compatible Apple/macOS toolchain", {}};
    if (target == "linux")
        return {target, false, "Planned", {}};
    throw std::runtime_error("BuildTargetError: target desconhecido '" + target + "'.");
}

std::vector<TargetToolchain> ToolchainManager::all()
{
    return {inspect("windows"),inspect("windows-x64"), inspect("web"), inspect("android"), inspect("android-tv"),
            inspect("linux"), inspect("macos"), inspect("ios")};
}
