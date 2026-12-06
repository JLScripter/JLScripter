#include "application/cli/registry_shell.hpp"
#include "application/cli/console.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/ai/process_runner.hpp"
#include "platform/external_process.hpp"
#include "jls_version.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace fs = std::filesystem;

namespace {
    std::string ambienteUtf8(const char * name) {
        #ifdef _WIN32
        const std::wstring key(name, name + std::char_traits < char >::length(name));
        const auto count = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
        if (!count)
        return {
    };
    std::vector < wchar_t > value(count);
    const auto length = GetEnvironmentVariableW(key.c_str(), value.data(), count);
    if (!length || length >= count)
    return {
};
const auto size = WideCharToMultiByte(CP_UTF8, 0, value.data(), length, nullptr, 0, nullptr,
    nullptr);
std::string result(size, '\0');
WideCharToMultiByte(CP_UTF8, 0, value.data(), length, result.data(), size, nullptr, nullptr);
return result;
#else
const auto * value = std::getenv(name);
return value?value: "";
#endif
}

fs::path executavelAtual() {
    #ifdef _WIN32
    std::vector < wchar_t > buffer(32768);
    const auto length = GetModuleFileNameW(nullptr, buffer.data(),
        static_cast < DWORD >(buffer.size()));
    if (length && length < buffer.size())
    return fs::path(std::wstring(buffer.data(), length));
    #elif defined(__APPLE__)
    uint32_t length = 0;
    _NSGetExecutablePath(nullptr, & length);
    std::vector < char > buffer(length);
    if (_NSGetExecutablePath(buffer.data(), & length) == 0)
    return fs::canonical(buffer.data());
    #else
    std::vector < char > buffer(32768);
    const auto length = readlink("/proc/self/exe", buffer.data(), buffer.size());
    if (length > 0 && static_cast < size_t >(length) < buffer.size())
    return fs::u8path(std::string(buffer.data(), length));
    #endif
    return {
};
}

bool arquivo(const fs::path & path) {
    std::error_code error;
    return fs::is_regular_file(path, error);
}

fs::path localizarInterface(const fs::path & executavel) {
    // Explicit overrides never silently fall back to a different installation.
    const auto configured = ambienteUtf8("JLS_REGISTRY_HOME");
    if (!configured.empty()) {
        const auto script = fs::u8path(configured) / "cli" / "index.mjs";
        return arquivo(script)?fs::absolute(script): fs::path {
    };
}
for (auto dir = executavel.parent_path(); !dir.empty(); dir = dir.parent_path()) {
    const auto installed = dir / "tools" / "jls-registrer" / "cli" / "index.mjs";
    if (arquivo(installed))
    return installed;
    // Never execute a CLI discovered in the user's current project directory.
    const auto checkout = dir / "jls-registrer" / "cli" / "index.mjs";
    if (arquivo(dir / "CMakeLists.txt") && arquivo(checkout))
    return checkout;
    if (dir == dir.root_path())
    break;
}
return {
};
}

#ifdef _WIN32
BOOL WINAPI protegerJlshell(DWORD event) {
    return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}
#else
void protegerJlshell(int) {
}
#endif

// The child borrows this console, not a new terminal or a captured Output pipe.
class ConsoleSession {
    public:
    ConsoleSession() {
        std::cout.flush();
        std::cerr.flush();
        #ifdef _WIN32
        for (size_t i = 0; i < 3; ++i) {
            handles[i] = GetStdHandle(streams[i]);
            valid[i] = GetConsoleMode(handles[i], & modes[i]) != 0;
        }
        inputPage = GetConsoleCP();
        outputPage = GetConsoleOutputCP();
        handler = SetConsoleCtrlHandler(protegerJlshell, TRUE) != 0;
        #else
        struct sigaction action {
    };
    action.sa_handler = protegerJlshell;
    sigemptyset(& action.sa_mask);
    handler = sigaction(SIGINT, & action, & previous) == 0;
    #endif
    ConsoleWin32::configurarModoExecucao();
}
~ConsoleSession() {
    #ifdef _WIN32
    if (handler)
    SetConsoleCtrlHandler(protegerJlshell, FALSE);
    for (size_t i = 0; i < 3; ++i)
    if (valid[i])
    SetConsoleMode(handles[i], modes[i]);
    if (inputPage)
    SetConsoleCP(inputPage);
    if (outputPage)
    SetConsoleOutputCP(outputPage);
    #else
    if (handler)
    sigaction(SIGINT, & previous, nullptr);
    #endif
}

private:
bool handler = false;
#ifdef _WIN32
const DWORD streams[3] = {
    STD_INPUT_HANDLE,
    STD_OUTPUT_HANDLE,
    STD_ERROR_HANDLE
};
HANDLE handles[3] {
};
DWORD modes[3] {
};
bool valid[3] {
};
UINT inputPage = 0,
outputPage = 0;
#else
struct sigaction previous {
};
#endif
};
}

bool RegistryShell::reconhece(const std::string & linha) {
    const auto start = linha.find_first_not_of(" \t");
    if (start == std::string::npos)
    return false;
    const auto end = linha.find_first_of(" \t", start);
    const auto command = linha.substr(start, end - start);
    return command == "jlsr" || command == "jls-registry";
}

int RegistryShell::executar(const std::vector < std::string > & argumentos) {
    const auto executavel = executavelAtual();
    const auto script = localizarInterface(executavel);
    if (script.empty()) {
        TerminalConsole::erro("JLS Registry nao encontrado nesta instalacao. Reinstale o componente "
            "tools/jls-registrer ou configure JLS_REGISTRY_HOME com a pasta jls-registrer.");
        return 1;
    }
    const auto configuredNode = ambienteUtf8("JLS_REGISTRY_NODE");
    const auto node =!configuredNode.empty()
    ?ExternalProcess::localizar({
    }, {
        configuredNode
    })
: ExternalProcess::localizar({
    "node.exe",
    "node"
    });
if (node.empty()) {
    TerminalConsole::erro("JLS Registry requer Node.js 24 ou superior no PATH. "
        "Tambem e possivel configurar JLS_REGISTRY_NODE com o executavel.");
    return 1;
}
const auto version = ExternalProcess::executar(node, {
    "--version"
    }, 3500);
int major = 0;
try {
    major = std::stoi(version.stdoutText.substr(1));
}
catch (...) {
}
if (!version.iniciado || version.exitCode != 0 || major < 24) {
    TerminalConsole::erro("O Node.js selecionado nao atende ao JLS Registry. Instale Node.js 24 ou superior.");
    return 1;
}
std::vector < std::string > args {
    script.u8string()
};
args.insert(args.end(), argumentos.begin(), argumentos.end());
std::map < std::string,
std::string > env {
    {
        "JLS_REG_JLS_PATH",
        executavel.u8string()
    },
    {
        "JLS_VERSION",
        JLS_VERSION
    }
};
if (ThemeManager::isNoColor())
env["NO_COLOR"] = "1";
ConsoleSession session;
const auto result = ProcessRunner::executarInterativo(node, args, env);
if (!result.erro.empty())
TerminalConsole::erro(result.erro);
std::cout << std::flush;
return result.iniciado?result.exitCode: 1;
}
