#include "application/cli/repl_history.hpp"

#include "application/cli/user_paths.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {
    bool safeHistoryPath(const fs::path & path) {
        for (auto part = fs::absolute(path); !part.empty(); part = part.parent_path()) {
            std::error_code error;
            if (fs::is_symlink(part, error))
            return false;
            #ifdef _WIN32
            const auto attributes = GetFileAttributesW(part.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES &&(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
            #endif
            if (part == part.root_path())
            break;
        }
        return true;
    }
    std::string encodeHistory(const std::string & input) {
        std::string result;
        for (char ch: input) {
            if (ch == '\\')
            result += "\\\\";
            else if (ch == '\n')
            result += "\\n";
            else if (ch == '\r')
            result += "\\r";
            else
            result += ch;
        }
        return result;
    }
    std::string decodeHistory(const std::string & input) {
        std::string result;
        for (std::size_t i = 0; i < input.size(); ++i) {
            if (input[i] == '\\' && i + 1 < input.size()) {
                const char next = input[++i];
                result += next == 'n'?'\n': next == 'r'?'\r'
                : next;
            }
            else
            result += input[i];
        }
        return result;
    }
}
void ReplHistory::configure(bool value, std::size_t maximum) {
    enabled = value;
    limit = std::clamp < std::size_t >(maximum, 1, 10000);
    if (!enabled)
    commands.clear();
    else if (commands.size() > limit)
    commands.erase(commands.begin(), commands.end() - static_cast < std::ptrdiff_t >(limit));
}

void ReplHistory::load() try {
    commands.clear();
    if (!enabled)
    return;
    std::error_code error;
    const auto path = UserPaths::history();
    if (!safeHistoryPath(path) || fs::file_size(path, error) > 40 * 1024 * 1024 || error)
    return;
    std::ifstream file(UserPaths::history(), std::ios::binary);
    std::string line;
    bool version2 = false,
    first = true;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r')
        line.pop_back();
        if (first && line == "# JLShell history v2") {
            version2 = true;
            first = false;
            continue;
        }
        first = false;
        if (version2)
        line = decodeHistory(line);
        if (!line.empty() && line.size() <= 4096 &&!isSensitive(line))
        commands.push_back(line);
        if (commands.size() > limit)
        commands.erase(commands.begin());
    }
}

catch (const std::exception &) {
    commands.clear();
}

void ReplHistory::add(const std::string & command) {
    if (!enabled || command.empty() || command.size() > 4096 || isSensitive(command))
    return;
    if (!commands.empty() && commands.back() == command)
    return;
    commands.push_back(command);
    if (commands.size() > limit)
    commands.erase(commands.begin(),
        commands.begin() + static_cast < std::ptrdiff_t >(commands.size() - limit));
    save();
}

const std::vector < std::string > & ReplHistory::entries() const noexcept {
    return commands;
}

bool ReplHistory::isSensitive(const std::string & command) {
    for (std::size_t i = 0; i < command.size(); ++i) {
        const auto ch = static_cast < unsigned char >(command[i]);
        if ((ch < 32 && ch != '\n' && ch != '\r' && ch != '\t') || ch == 127) return true;
        if (ch == 0xC2 && i + 1 < command.size() && static_cast < unsigned char >(command[i + 1]) >= 0x80 && static_cast < unsigned char >(command[i + 1]) <= 0x9F) return true;
    }
    std::string lower = command;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char value) {
        return static_cast < char >(std::tolower(value));
        });
    for (const char * marker: {
        "senha",
        "password",
        "secret",
        "token",
        "api_key",
        "api-key",
        "apikey",
        "private_key",
        "chave_privada",
        "authorization",
        "cookie",
        "bearer"
        })
    if (lower.find(marker) != std::string::npos)
    return true;
    return false;
}

void ReplHistory::clear() {
    commands.clear();
    save();
}

void ReplHistory::save() const try {
    const fs::path destination = UserPaths::history();
    if (!safeHistoryPath(destination))
    return;
    std::error_code error;
    fs::create_directories(destination.parent_path(), error);
    if (error)
    return;
    const fs::path temporary = fs::u8path(destination.u8string() + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    std::string contents = "# JLShell history v2\n";
    for (const auto & command: commands)
    contents += encodeHistory(command) + '\n';
    bool written = false;
    #ifdef _WIN32
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, & token))
    return;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, & size);
    std::vector < unsigned char > user(size);
    if (!GetTokenInformation(token, TokenUser, user.data(), size, & size)) {
        CloseHandle(token);
        return;
    }
    LPWSTR sid = nullptr;
    const bool gotSid = ConvertSidToStringSidW(reinterpret_cast < TOKEN_USER * >(user.data())->User.Sid,
        
        & sid) != 0;
    CloseHandle(token);
    if (!gotSid)
    return;
    const std::wstring sddl = L"D:P(A;;FA;;;SY)(A;;FA;;;" + std::wstring(sid) + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1,
        & descriptor, nullptr))
    return;
    SECURITY_ATTRIBUTES attributes {
        sizeof(SECURITY_ATTRIBUTES),
        descriptor,
        FALSE
    };
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, & attributes, CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    LocalFree(descriptor);
    if (file == INVALID_HANDLE_VALUE)
    return;
    DWORD count = 0;
    written = WriteFile(file, contents.data(), static_cast < DWORD >(contents.size()), & count,
        nullptr) && count == contents.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (written)
    MoveFileExW(temporary.c_str(), destination.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    #else
    const int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (file < 0)
    return;
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto count = write(file, contents.data() + offset, contents.size() - offset);
        if (count <= 0)
        break;
        offset += static_cast < std::size_t >(count);
    }
    written = offset == contents.size() && fsync(file) == 0;
    close(file);
    if (written)
    fs::rename(temporary, destination, error);
    #endif
    fs::remove(temporary, error);
}
catch (const std::exception &) {
    /* History is optional; keep the REPL usable. */
}
