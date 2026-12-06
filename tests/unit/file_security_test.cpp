#include "runtime/files/file_core_module.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "diagnostics/runtime_error.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <future>
#endif

namespace fs = std::filesystem;
using namespace jls::files;
void check(bool value, const char *message)
{
    if (!value)
        throw std::runtime_error(message);
}
template <class Callback>
void denied(Callback callback)
{
    try
    {
        callback();
    }
    catch (const JLRuntimeError &failure)
    {
        check(failure.category == "FilePermissionError", "Wrong denial category");
        return;
    }
    throw std::runtime_error("Filesystem boundary did not deny the request");
}
#ifdef _WIN32
void checkSharingViolation(const FileService &service, const fs::path &file)
{
    const auto openReader = [&]
    {
        const auto reader = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(reader != INVALID_HANDLE_VALUE, "Could not open fixture without delete sharing");
        return std::unique_ptr<void, decltype(&CloseHandle)>(reader, &CloseHandle);
    };
    const auto path = file.u8string();
    auto reader = openReader();
    bool blocked = false;
    try
    {
        service.atomicWrite(path, "BAD");
    }
    catch (const JLRuntimeError &failure)
    {
        blocked = failure.category == "FileBusyError";
    }
    reader.reset();
    check(blocked, "A persistent sharing violation was not reported");
    check(service.readText(path) == "ATOMIC", "Failed replacement changed the original file");
    for (const auto &entry : fs::directory_iterator(file.parent_path()))
        check(entry.path().filename().u8string().find(".jls-tmp-") == std::string::npos,
              "Failed replacement left the temporary file behind");

    auto releaseReader = std::async(std::launch::async, [reader = openReader()]() mutable
    {
        Sleep(100);
        reader.reset();
    });
    service.atomicWrite(path, "RECOVERED");
    releaseReader.get();
    check(service.readText(path) == "RECOVERED", "Transient sharing violation prevented atomic replacement");
}
#endif

int main()
{
    const auto root = fs::temp_directory_path() / fs::u8path("jls-file-security-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(root);
    try
    {
        const auto file = (root / "safe.txt").u8string();
        const auto local = FileService::local();
        local.write(file, "SAFE");
        const FileService remote({jls::system::Origin::RemoteRequest, false, false, false, root});
        denied([&]
               { remote.readText(file); });
        denied([&]
               { remote.write(file, "BAD"); });
        const FileService untrusted({jls::system::Origin::ExtensionRequest, false, true, true, root});
        denied([&]
               { untrusted.readText(file); });
        denied([&]
               { untrusted.remove(file); });
        const FileService ai({jls::system::Origin::AiRequest, true, true, false, root});
        check(ai.readText(file) == "SAFE", "Authorized confined read failed");
        denied([&]
               { ai.write(file, "BAD"); });
        denied([&]
               { ai.readText((root / ".." / "private.txt").u8string()); });
        denied([&]
               { ai.readText((fs::path(root.u8string() + "-other") / "private.txt").u8string()); });
        std::error_code linkError;
        fs::create_directory_symlink(root.parent_path(), root / "escape", linkError);
        if (!linkError)
            denied([&]
                   { ai.readText((root / "escape" / "private.txt").u8string()); });
        else
            std::cout << "Directory symlink fixture unavailable on this host; lexical boundaries still tested.\n";
        check(local.readText(file) == "SAFE", "A denied request mutated real contents");
        local.atomicWrite(file, "ATOMIC");
        check(local.readText(file) == "ATOMIC", "Atomic write did not persist");
        check(!local.create(file), "Exclusive create overwrote existing file");
        check(local.readText(file) == "ATOMIC", "Exclusive create truncated real contents");
#ifdef _WIN32
        checkSharingViolation(local, fs::u8path(file));
#endif
        std::weak_ptr<Object> owned;
        {
            auto value = metadataValue(local.info(file));
            owned = value.objetoRetido;
            check(value.objeto != nullptr, "Metadata is not an Object");
        }
        check(owned.expired(), "Filesystem result ownership leaked an Object");
        fs::remove_all(root);
        std::cout << "File permissions, canonical containment, no-overwrite, atomic persistence and Object lifetime OK\n";
        return 0;
    }
    catch (const std::exception &failure)
    {
        std::cerr << failure.what() << '\n';
        std::error_code ignored;
        fs::remove_all(root, ignored);
        return 1;
    }
}
