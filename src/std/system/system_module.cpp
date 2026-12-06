#include "std/system/system_module.hpp"
#include "std/common/module_utils.hpp"
#include "std/fs/fs_operations.hpp"
#include "runtime/files/file_service.hpp"
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#else
#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace {
    std::string architecture() {
        #if defined(__aarch64__) || defined(_M_ARM64)
        return "arm64";
        #elif defined(__arm__) || defined(_M_ARM)
        return "arm";
        #elif defined(__x86_64__) || defined(_M_X64)
        return "x64";
        #else
        return "x86";
        #endif
    }
    std::string hostArchitecture() {
        #ifdef _WIN32
        SYSTEM_INFO info {
    };
    GetNativeSystemInfo(& info);
    switch (info.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: return "x64";
        case PROCESSOR_ARCHITECTURE_INTEL: return "x86";
        case PROCESSOR_ARCHITECTURE_ARM64: return "arm64";
        case PROCESSOR_ARCHITECTURE_ARM: return "arm";
        default: return "unknown";
    }
    #else
    utsname info {
};
if (uname(& info) != 0) return "unknown";
const std::string machine = info.machine;
if (machine == "x86_64" || machine == "amd64") return "x64";
if (machine == "aarch64" || machine == "arm64") return "arm64";
if (machine.rfind("arm", 0) == 0) return "arm";
if (machine == "i386" || machine == "i686") return "x86";
return machine;
#endif
}
std::string username() {
    #ifdef _WIN32
    wchar_t name[32768];
    DWORD count = 32768;
    if (GetUserNameW(name, & count) && count > 1) {
        const int length = WideCharToMultiByte(CP_UTF8, 0, name, static_cast < int >(count - 1),
            nullptr, 0, nullptr, nullptr);
        std::string result(static_cast < std::size_t >(length), '\0');
        WideCharToMultiByte(CP_UTF8, 0, name, static_cast < int >(count - 1), result.data(), length,
            nullptr, nullptr);
        return result;
    }
    #else
    passwd entry {
},
* result = nullptr;
std::vector < char > buffer(65536);
if (getpwuid_r(geteuid(), & entry, buffer.data(), buffer.size(),
    & result) == 0 && result && entry.pw_name) return entry.pw_name;
#endif
for (const auto * key: {
    "USERNAME",
    "USER"
    }) if (const auto * value = std::getenv(key); value && * value) return value;
return "";
}
}
Module * SystemModule::criar() {
    auto * system = new Module("system");
    auto * file = new Module("system.file");
    auto * folder = new Module("system.folder");
    system->definirNativo("os", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 0, 0, "system.os");
            #ifdef _WIN32
            return Value::fromString("windows");
            #elif defined(__APPLE__)
            return Value::fromString("macos");
            #elif defined(__linux__)
            return Value::fromString("linux");
            #else
            return Value::fromString("unknown");
            #endif
        });
    system->definirNativo("architecture", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 0, 0,
            "system.architecture"); return Value::fromString(architecture());
        });
    system->definirNativo("hostArchitecture", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 0, 0,
            "system.hostArchitecture"); return Value::fromString(hostArchitecture());
        });
    system->definirNativo("username", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 0, 0,
            "system.username"); return Value::fromString(username());
        });
    system->definirAliasNativo("so", "os");
    system->definirAliasNativo("arquitetura", "architecture");
    system->definirAliasNativo("arquiteturaMaquina", "hostArchitecture");
    system->definirAliasNativo("usuario", "username");
    file->definirNativo("exists", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.file.exists"); return Value::fromBoolean(jls::files::FileService::local().info(ModuleUtils::texto(args,
                
            0, "system.file.exists")).exists);
        });
    file->definirNativo("read", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.file.read"); return Value::fromString(jls::files::FileService::local().readRaw(ModuleUtils::texto(args,
                
            0, "system.file.read")));
        });
    file->definirNativo("write", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 2, 2, "system.file.write");
            const auto path = ModuleUtils::texto(args, 0,
                "system.file.write"); const auto text = ModuleUtils::texto(args, 1,
                    "system.file.write");
            jls::files::FileService::local().write(path, text); return Value::null();
        });
    file->definirNativo("delete", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.file.delete"); return Value::fromBoolean(jls::files::FileService::local().remove(ModuleUtils::texto(args,
                
            0, "system.file.delete")));
        });
    file->definirNativo("size", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.file.size"); const auto path = ModuleUtils::texto(args, 0, "system.file.size");
            const auto service = jls::files::FileService::local(); service.regular(service.path(path),
                
                "system.file.size"); return Value::fromNumber(static_cast < double >(jls::files::FileService::local().info(path).size));
        });
    file->definirNativo("extension", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.file.extension"); return Value::fromString(jls::files::FileService::local().path(ModuleUtils::texto(args,
                
            0, "system.file.extension")).extension().u8string());
        });
    file->definirAliasNativo("existe", "exists");
    file->definirAliasNativo("ler", "read");
    file->definirAliasNativo("escrever", "write");
    file->definirAliasNativo("create", "write");
    file->definirAliasNativo("criar", "write");
    file->definirAliasNativo("apagar", "delete");
    file->definirAliasNativo("tamanho", "size");
    file->definirAliasNativo("extensao", "extension");
    folder->definirNativo("create", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.folder.create"); return Value::fromBoolean(FsOperations::createDirectory(ModuleUtils::texto(args,
                
            0, "system.folder.create")));
        });
    folder->definirNativo("delete", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 2,
            "system.folder.delete"); return Value::fromNumber(static_cast < double >(FsOperations::removeDirectory(ModuleUtils::texto(args,
                
            0, "system.folder.delete"), args.size() == 2 && FsOperations::recursiveRemoval(args[1]))));
        });
    folder->definirNativo("list", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.folder.list"); return FsOperations::listNames(ModuleUtils::texto(args, 0,
            "system.folder.list"));
        });
    folder->definirNativo("current", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 0, 0,
            "system.folder.current"); return Value::fromString(FsOperations::currentDirectory());
        });
    folder->definirNativo("cd", [](const std::vector < Value > & args) {
        ModuleUtils::quantidade(args, 1, 1,
            "system.folder.cd"); return Value::fromString(FsOperations::changeDirectory(ModuleUtils::texto(args,
                
            0, "system.folder.cd")));
        });
    folder->definirAliasNativo("criar", "create");
    folder->definirAliasNativo("apagar", "delete");
    folder->definirAliasNativo("listar", "list");
    folder->definirAliasNativo("atual", "current");
    folder->definirAliasNativo("entrar", "cd");
    system->definir("file", Value::fromModule(file));
    system->definir("arquivo", Value::fromModule(file));
    system->definir("folder", Value::fromModule(folder));
    system->definir("pasta", Value::fromModule(folder));
    return system;
}
