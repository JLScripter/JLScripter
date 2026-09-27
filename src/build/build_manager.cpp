#include "build_manager.hpp"
#include "toolchain_manager.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;
namespace
{
fs::path executablePath()
{
#ifdef _WIN32
    std::wstring buffer(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (size == 0 || size >= buffer.size()) throw std::runtime_error("BuildError: não foi possível localizar o runtime atual.");
    buffer.resize(size);
    return fs::path(buffer);
#else
    return fs::canonical("/proc/self/exe");
#endif
}

std::string safeName(std::string value)
{
    value.erase(std::remove_if(value.begin(), value.end(), [](unsigned char ch) {
        return !(std::isalnum(ch) || ch == '-' || ch == '_');
    }), value.end());
    if (value.empty()) value = "JLScriptApp";
    return value;
}

void copyTree(const fs::path &source, const fs::path &destination)
{
    if (!fs::exists(source)) return;
    fs::create_directories(destination);
    for (const auto &item : fs::recursive_directory_iterator(source))
    {
        const fs::path relative = fs::relative(item.path(), source);
        const fs::path target = destination / relative;
        if (item.is_directory()) fs::create_directories(target);
        else if (item.is_regular_file()) { fs::create_directories(target.parent_path()); fs::copy_file(item.path(), target, fs::copy_options::overwrite_existing); }
    }
}
}

BuildResult BuildManager::build(const BuildRequest &request)
{
    if (!fs::is_regular_file(request.entry)) throw std::runtime_error("BuildError: arquivo não encontrado: " + request.entry.u8string());
    const TargetToolchain toolchain = ToolchainManager::inspect(request.target);
    if (request.target != "windows")
        throw std::runtime_error("BuildTargetUnavailable: target '" + request.target + "' — " + toolchain.status + ". Nenhum artefato falso foi criado.");
    if (!toolchain.ready) throw std::runtime_error("BuildToolchainMissing: Windows — " + toolchain.status + ".");

    const fs::path root = request.project ? request.project->root : request.entry.parent_path();
    const std::string appName = safeName(request.project ? request.project->name : request.entry.stem().u8string());
    const fs::path output = root / "dist" / "windows" / appName;
    const fs::path cache = root / "build" / "windows" / appName;
    fs::create_directories(cache);
    fs::create_directories(output);

    const fs::path runtime = executablePath();
    const fs::path appExecutable = output / (appName + ".exe");
    fs::copy_file(runtime, appExecutable, fs::copy_options::overwrite_existing);
    fs::copy_file(request.entry, output / "app.jls", fs::copy_options::overwrite_existing);
    for (const auto &item : fs::directory_iterator(runtime.parent_path()))
        if (item.is_regular_file() && item.path().extension() == ".dll")
            fs::copy_file(item.path(), output / item.path().filename(), fs::copy_options::overwrite_existing);
    copyTree(root / "assets", output / "assets");
    std::ofstream sidecar(output / "jls.app", std::ios::trunc);
    sidecar << "entry=app.jls\nmode=" << (request.mode == BuildMode::Release ? "release" : "debug") << "\n";
    std::ofstream metadata(output / "build-info.txt", std::ios::trunc);
    metadata << "name=" << appName << "\ntarget=windows\nmode="
             << (request.mode == BuildMode::Release ? "release" : "debug") << "\n";
    return {appExecutable, "windows"};
}

void BuildManager::clean(const fs::path &root, bool all)
{
    const fs::path absolute = fs::absolute(root);
    const fs::path build = absolute / "build";
    const fs::path cache = absolute / ".jls" / "build-cache";
    if (fs::exists(build)) fs::remove_all(build);
    if (fs::exists(cache)) fs::remove_all(cache);
    if (all)
    {
        const fs::path dist = absolute / "dist";
        if (fs::exists(dist)) fs::remove_all(dist);
    }
}
